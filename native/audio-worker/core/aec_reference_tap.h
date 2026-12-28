#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

#include "audio_frame.h"
#include "constants.h"
#include "playback_driver.h"

namespace diis::audio {

// One reference frame delivered to the AEC engine: the PCM that crossed the
// device-write boundary plus the output-ledger row metadata it is aligned to.
// `header.start_sample`/`end_sample` are the ledger write-cursor range (not the
// submit-side cursor), `header.generation` is the playback generation at
// write-out, and `written_ns` is the sink's steady-clock instant the frame's
// last byte entered the device buffer (docs/22 §参考信号链路). The PCM is a
// private copy owned by this frame (never aliases the staging ring).
struct ReferenceFrame {
  FrameHeader header{};
  std::uint64_t written_ns = 0;
  std::array<std::uint8_t, kMaxPayloadBytes> pcm{};
};

// Configuration of the optional AEC reference tee.
struct AecReferenceTapConfig {
  // Master switch. Off (default) installs no write-out observer on the sink
  // core and copies no PCM: the P5 write-out path stays zero-copy. On installs
  // the observer and copies each written frame into the bounded queue.
  bool enabled = false;
  // Bounded queue depth in 10 ms frames (default 640 ms). When full, the
  // oldest queued reference frame is dropped and counted in
  // `overflow_frames()`; the sink's own ledger/output path is never affected.
  std::size_t queue_capacity = 64;
};

// Write-out-side reference tee (P6-V2, issue #71).
//
// Attaches to a `PlaybackSinkCore` as its optional write observer. Every
// `mark_written` call while enabled copies the complete frame PCM into a
// preallocated queue slot and stamps the exact ledger row metadata
// (generation/sequence/start_sample/end_sample/written_ns). The consumer pops
// frames with `pop()` for `AECProvider::pushReference`.
//
// Generation binding: `reference_generation()` reads the same atomic
// `playback_generation` the P5 driver owns (no new generation concept). When
// that value advances, `sync_generation()` (also run implicitly by `pop()`
// and on the next write-out) records the old generation as invalidated,
// purges queued frames from the old generation, and rejects any write-out
// whose frame was popped before the switch. Consumers must report the
// reference frame's generation as `AecObservation.reverse_generation`; the
// frozen TS gate then fails closed with `REVERSE_GENERATION_MISMATCH` for old
// evidence (TEST-BRG-006).
//
// Threading: `on_frame_written` runs on the single sink write-out thread;
// `pop`/`sync_generation` may run on another thread (e.g. capture/AEC process
// loop); the queue is mutex-protected. The disabled fast path is one atomic
// load and returns before any lock or copy.
class AecReferenceTap {
 public:
  explicit AecReferenceTap(const std::atomic<std::uint64_t>& playback_generation,
                           AecReferenceTapConfig config = {});
  ~AecReferenceTap();

  AecReferenceTap(const AecReferenceTap&) = delete;
  AecReferenceTap& operator=(const AecReferenceTap&) = delete;

  // Attach/detach the sink core write observer. The tap must be detached (or
  // destroyed) before the sink core is destroyed. Attaching while disabled
  // leaves the sink core without an observer (zero-copy path).
  void attach(PlaybackSinkCore& core);
  void detach();

  // Runtime switch. Enabling installs the sink observer; disabling removes it
  // and stops PCM copies immediately.
  void set_enabled(bool enabled);
  bool enabled() const;

  // Current reference generation = current playback generation (single source
  // of truth: the P5 driver's atomic).
  std::uint64_t reference_generation() const;
  bool is_current_generation(std::uint64_t generation) const;

  // Detect a playback-generation advance since the last sync, invalidate any
  // queued old-generation reference frames, and return true when it advanced.
  // Old frames are counted in `invalidated_frames()` and their generation is
  // recorded in `last_invalidated_generation()`.
  bool sync_generation();

  // Pop the oldest queued reference frame of the current generation into
  // `out` (returns false when empty or only stale frames remained).
  bool pop(ReferenceFrame& out);

  // Drop all queued reference frames (AEC reset invalidates pre-reset reference
  // data). Dropped frames are counted in `invalidated_frames()`. Returns the
  // number of dropped frames; subsequent pops only see writes that completed
  // after this call.
  std::size_t purge_queued();

  std::uint64_t available() const;
  std::size_t queue_capacity() const { return capacity_; }

  // Observability counters (never reset).
  std::uint64_t copied_frames() const;             // PCM copied at write-out
  std::uint64_t overflow_frames() const;           // oldest queued dropped
  std::uint64_t invalidated_frames() const;        // queued old-gen purged
  std::uint64_t stale_writeout_frames() const;     // write-outs from old gen
  std::uint64_t generation_switches() const;       // observed gen advances
  std::uint64_t last_invalidated_generation() const;

 private:
  static void write_thunk(void* context, const FrameHeader& header,
                          const std::uint8_t* pcm, std::size_t bytes,
                          const PlaybackLedgerEntry& entry);
  void handle_write(const FrameHeader& header, const std::uint8_t* pcm,
                    std::size_t bytes, const PlaybackLedgerEntry& entry);
  bool sync_generation_locked();

  const std::atomic<std::uint64_t>& playback_generation_;
  const std::size_t capacity_;

  PlaybackSinkCore* attached_core_ = nullptr;
  std::atomic<bool> enabled_{false};

  mutable std::mutex mu_;
  std::vector<ReferenceFrame> queue_;
  std::size_t head_ = 0;
  std::size_t count_ = 0;
  std::uint64_t last_generation_ = 0;

  std::atomic<std::uint64_t> copied_frames_{0};
  std::atomic<std::uint64_t> overflow_frames_{0};
  std::atomic<std::uint64_t> invalidated_frames_{0};
  std::atomic<std::uint64_t> stale_writeout_frames_{0};
  std::atomic<std::uint64_t> generation_switches_{0};
  std::atomic<std::uint64_t> last_invalidated_generation_{0};
};

}  // namespace diis::audio
