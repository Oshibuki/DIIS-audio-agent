#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

#include "audio_frame.h"
#include "constants.h"
#include "frame_ring.h"
#include "playback_controller.h"

namespace diis::audio {

// Logical waterline in 10 ms frames: kPlaybackStagingSeconds (2.0 s) -> 200
// frames. The physical staging ring is next_power_of_two(200) = 256 frames
// (2.56 s), so the waterline must be enforced by the producer before calling
// `PlaybackController::submit`; a gated producer never reaches the ring's
// drop-oldest branch and `FrameRing::dropped()` stays 0 (ADR-020 decision 7,
// docs/20 §播放验收链路). The frozen P3 classes are composed, never modified.
constexpr std::size_t kPlaybackWaterlineFrames = frames_for_seconds(kPlaybackStagingSeconds);
static_assert(kPlaybackWaterlineFrames == 200);
static_assert(kPlaybackWaterlineFrames < kPlaybackRingFrames);

// Outcome of one gated submit attempt.
enum class SubmitResult {
  Submitted,  // header built + PlaybackController::submit accepted
  Stopped,    // session stop signal set or controller no longer Running
  TimedOut,   // waterline held the frame back for the whole wait budget
  Invalid,    // payload rejected (size/alignment)
};

// Single-producer gate in front of the P3 PlaybackController. The caller
// (playback harness / P5 driver) owns `playback_generation` and bumps it
// monotonically on segment switch or in-flight cancellation; every submitted
// frame header carries the generation current at submit time (issue #62).
class BackpressureSubmitter {
 public:
  BackpressureSubmitter(PlaybackController& controller, FrameRing& staging,
                        const std::atomic<std::uint64_t>& playback_generation);

  // Blocks (polling wait, wakeable by signal_stop()) while the staging ring is
  // at or above the 200-frame logical waterline, then submits exactly once via
  // PlaybackController::submit. `wait_budget` bounds the block; on expiry the
  // frame is NOT dropped and NOT pushed — the caller retries or aborts, which
  // is what keeps `FrameRing::dropped()` identically 0.
  SubmitResult submit_frame(const void* pcm, std::size_t bytes,
                            std::chrono::milliseconds wait_budget);

  // Wait-release signal for the producer side. Deliberately does not touch
  // PlaybackController state: `explicit_stop()` stays reserved for terminating
  // a whole playback session (StopAccepted is irreversible; segment switches
  // use generation filtering only). The stop signal is terminal for this
  // submitter instance — a fresh session constructs a fresh submitter (the
  // irreversible-stop semantics match the controller; there is deliberately
  // no clear/reset).
  void signal_stop();
  bool stop_requested() const;

  std::uint64_t submitted_frames() const;
  std::uint64_t submitted_samples() const;  // per-channel samples handed over
  std::uint64_t backpressure_events() const;  // submits that had to wait
  std::uint64_t wait_timeouts() const;        // submits released by budget
  std::uint64_t invalid_submits() const;
  std::uint64_t peak_staged_frames() const;   // high-water mark of staging.size()
  std::uint64_t staged_frames() const;        // staging.size() right now
  std::uint64_t ring_dropped() const;         // FrameRing::dropped() (must stay 0)

 private:
  PlaybackController& controller_;
  FrameRing& staging_;
  const std::atomic<std::uint64_t>& playback_generation_;

  mutable std::mutex mu_;
  std::condition_variable cv_;
  std::atomic<bool> stop_requested_{false};

  // Producer-thread-only accounting (single producer by construction); read
  // through atomics below for cross-thread stats snapshots.
  std::uint64_t sequence_ = 0;
  std::uint64_t sample_cursor_ = 0;
  std::uint64_t last_generation_ = 0;
  bool have_last_generation_ = false;

  std::atomic<std::uint64_t> submitted_frames_{0};
  std::atomic<std::uint64_t> submitted_samples_{0};
  std::atomic<std::uint64_t> backpressure_events_{0};
  std::atomic<std::uint64_t> wait_timeouts_{0};
  std::atomic<std::uint64_t> invalid_submits_{0};
  std::atomic<std::uint64_t> peak_staged_frames_{0};
};

// One row of the output ledger: the exact per-frame record written to
// `pw_stream` (docs/20 §007 重叠样本度量, issue-55 §E4 逐帧账本; docs/21
// 切换重叠样本数). Rows are booked at the device-write instant, not at
// submit or pop time (P5 fix P0-1): `start_sample`/`end_sample` are
// consecutive on the sink's write cursor (only frames actually handed to
// the device occupy positions), `written_ns` is the sink's steady clock at
// the moment the frame's last byte was written into the PipeWire buffer,
// and `timestamp_ns` keeps the submitter's submit-side stamp for
// cross-checking the two clocks. Old-generation frames that are popped and
// discarded produce NO row: their samples never reached the device.
struct PlaybackLedgerEntry {
  std::uint64_t generation = 0;
  std::uint64_t sequence = 0;
  std::uint64_t start_sample = 0;
  std::uint64_t end_sample = 0;  // exclusive, on the write cursor
  std::uint64_t written_ns = 0;  // steady clock at device write-out
  std::uint64_t timestamp_ns = 0;  // submitter-side steady clock at submit
  std::size_t bytes = 0;
};

// PipeWire-independent consumer core: pops 10 ms frames from the staging ring,
// applies the monotonic generation filter, keeps the frontier counters and the
// output ledger. `PipeWirePlaybackSink` drives it from its `on_process`
// callback; CI unit tests drive it directly (issue #62: no PipeWire needed).
class PlaybackSinkCore {
 public:
  struct ConsumedFrame {
    FrameHeader header{};
    std::array<std::uint8_t, kMaxPayloadBytes> bytes{};
    std::size_t len = 0;
  };

  enum class Outcome {
    Emitted,  // current-generation frame ready for device output
    Starved,  // staging ring empty; caller zero-fills (underrun)
  };

  // Optional write-out observer (P6-V2 AEC reference tee, docs/22
  // §参考信号链路). Invoked by mark_written() at the device-write instant,
  // after the ledger row is appended, with a read-only view of the full frame
  // PCM and the exact ledger row metadata (generation/start_sample/
  // end_sample/written_ns). The observer decides whether to copy. When no
  // observer is installed (the default), mark_written performs no callback and
  // next_output_frame snapshots no PCM — the existing zero-copy path.
  // next_output_frame()/mark_written() remain single-consumer-thread calls;
  // the observer may however be replaced from a composition/control thread.
  using WriteObserver = void (*)(void* context, const FrameHeader& header,
                                 const std::uint8_t* pcm, std::size_t bytes,
                                 const PlaybackLedgerEntry& entry);

  PlaybackSinkCore(FrameRing& staging,
                   const std::atomic<std::uint64_t>& playback_generation);

  // Pops until a frame whose header.generation equals the current
  // `playback_generation` arrives (stale frames are dropped and counted in
  // `discarded_stale_frames`, never reaching the device or the ledger) or the
  // ring runs dry. The frame is only handed to the caller here; the ledger
  // row and the consumed-frontier counters are booked by `mark_written` once
  // the bytes have actually been written into the device buffer.
  Outcome next_output_frame(ConsumedFrame& out);

  // Book the write-out of a frame returned by `next_output_frame` at the
  // instant its last byte lands in the `pw_stream` buffer: advances the
  // device write cursor by the frame's samples, appends the output-ledger
  // row (generation/sequence/write-cursor sample range + `written_ns` +
  // submit-side timestamp) and counts it on the consumed frontier. Callers
  // that pop a frame and then never write it (mid-teardown abandonment) must
  // not call this; the ledger then honestly reflects only what the device
  // received (issue #65 P0-1 fix: the overlap judgement is computed from
  // these write-clock rows, not from submit-side sample intervals).
  void mark_written(const ConsumedFrame& frame, std::uint64_t written_ns);

  // Book a zero-fill the caller wrote because the ring was empty. Counted in
  // 10 ms frame units (rounded up) and classified honestly:
  //  - first active process cycle (caller books via record_startup_zero):
  //    stream-start queue fill (`startup_zero_frames`) — a PW_DIRECTION_OUTPUT
  //    stream requests its whole buffer queue on that cycle, exceeding any
  //    pre-primed content;
  //  - after set_end_of_stream(): expected stream-end padding
  //    (`tail_zero_frames`);
  //  - otherwise: a real supply failure *during* playback
  //    (`underrun_frames`). All three are reported; none is hidden.
  void set_end_of_stream();
  bool end_of_stream() const;
  void record_startup_zero(std::size_t zeroed_bytes);
  void record_underrun(std::size_t zeroed_bytes);

  std::uint64_t output_frames() const;
  std::uint64_t output_samples() const;    // per-channel samples written out
  std::uint64_t underrun_frames() const;   // mid-stream zero-filled units
  std::uint64_t startup_zero_frames() const;
  std::uint64_t tail_zero_frames() const;  // post-EOS stream-end padding units
  std::uint64_t discarded_stale_frames() const;
  std::uint64_t ledger_entries() const;    // rows currently buffered
  std::uint64_t ledger_overflow() const;   // rows evicted from capped ledger

  // Move out buffered ledger rows for export (harness JSONL).
  std::vector<PlaybackLedgerEntry> drain_ledger();

  // Install/remove the optional write-out observer. Installing a non-null
  // observer enables the full-payload snapshot needed when the sink advances
  // a split-frame pending cursor before mark_written; clearing it restores
  // the zero-copy write path.
  void set_write_observer(void* context, WriteObserver observer);
  void clear_write_observer();
  bool has_write_observer() const;

  // --- P6 fast-drain cutoff mode (issue #74, docs/22 §Sink 快速排空截流模式) ---
  // Arms the cutoff flag (thread-safe; called by the composition layer once
  // PlaybackController::explicit_stop() has been accepted). From that instant
  // next_output_frame refuses to pop from the staging ring (returns Starved
  // without touching the ring); the single ring consumer then calls
  // activate_cutoff() to discard the resident frames exactly once.
  void request_cutoff() noexcept;
  bool cutoff_requested() const;
  // Consumer-side activation: pops every frame still resident in staging and
  // classifies it once — stale generation -> discarded_stale_frames, active
  // generation -> discarded_unwritten. No ledger row is produced for any of
  // them. Idempotent (later calls are no-ops).
  void activate_cutoff();
  bool cutoff_active() const;
  // Book a zero-fill the sink wrote while draining in cutoff mode. Counted in
  // its own drain_zero_frames bucket (10 ms frame units, rounded up) and
  // never mixed with startup_zero/tail_zero/underrun.
  void record_drain_zero(std::size_t zeroed_bytes);
  // Book frames abandoned without reaching the ledger (e.g. a popped but not
  // yet written pending frame when cutoff begins) so the identity
  // submitted = written + discarded_stale + discarded_unwritten stays exact.
  void record_discarded_unwritten(std::size_t frames = 1);
  // Stamps the device-drain completion instant (idempotent, first call wins).
  void mark_drain_complete(std::uint64_t complete_ns);
  std::uint64_t discarded_unwritten() const;
  std::uint64_t drain_zero_frames() const;
  std::uint64_t drain_complete_ns() const;
  bool drain_complete() const;

 private:
  FrameRing& staging_;
  const std::atomic<std::uint64_t>& playback_generation_;

  mutable std::mutex mu_;
  std::vector<PlaybackLedgerEntry> ledger_;
  std::uint64_t ledger_overflow_ = 0;
  std::uint64_t written_cursor_samples_ = 0;  // device write cursor
  std::atomic<bool> end_of_stream_{false};
  std::uint64_t output_frames_ = 0;
  std::uint64_t output_samples_ = 0;
  std::uint64_t underrun_frames_ = 0;
  std::uint64_t startup_zero_frames_ = 0;
  std::uint64_t tail_zero_frames_ = 0;
  std::uint64_t discarded_stale_frames_ = 0;

  std::atomic<WriteObserver> write_observer_{nullptr};
  std::atomic<void*> write_observer_context_{nullptr};
  // Full payload of the frame popped by next_output_frame, captured only while
  // a write observer is installed: PipeWirePlaybackSink::fill_from_core may
  // memmove/shrink the caller's pending frame across quantum buffers before
  // mark_written, and the observer must still receive the complete PCM.
  std::array<std::uint8_t, kMaxPayloadBytes> popped_pcm_{};
  bool have_popped_pcm_ = false;

  std::atomic<bool> cutoff_requested_{false};
  std::atomic<bool> cutoff_active_{false};
  std::uint64_t discarded_unwritten_ = 0;
  std::uint64_t drain_zero_frames_ = 0;
  bool drain_complete_ = false;
  std::uint64_t drain_complete_ns_ = 0;
};

// Periodic (submitted, consumed) frontier sampler for TEST-TTS-004-style
// assertions: consumed must never exceed submitted and neither frontier may
// regress between samples (issue-55 §测试接缝 3).
class FrontierMonitor {
 public:
  static constexpr std::size_t kMaxSamplesInLedger = 4096;

  void sample(std::uint64_t submitted_samples, std::uint64_t consumed_samples);

  std::uint64_t samples() const { return samples_; }
  std::uint64_t violations() const { return violations_; }
  std::uint64_t last_submitted_samples() const { return prev_submitted_; }
  std::uint64_t last_consumed_samples() const { return prev_consumed_; }

 private:
  std::uint64_t samples_ = 0;
  std::uint64_t violations_ = 0;
  bool have_prev_ = false;
  std::uint64_t prev_submitted_ = 0;
  std::uint64_t prev_consumed_ = 0;
};

}  // namespace diis::audio
