#pragma once

#include <cstddef>
#include <cstdint>

#include "playback_controller.h"
#include "playback_driver.h"

namespace diis::audio {

// P6 issue #74: sink-level fast-drain cutoff mode composition seam (docs/22
// §Sink 快速排空截流模式). PipeWire-free: the real `PipeWirePlaybackSink`
// process callback drives the same `PlaybackSinkCore` primitives; this gate
// models the stop-triggered drain cycle with an injectable clock for CI E3
// assertions (synthetic clock — never an E4 physical-silence measurement) and
// carries the configurable cutoff switch.
//
// Default behavior is unchanged: unless trigger() is called (and `enabled` is
// true), staged frames keep draining through the P5 path.
struct PlaybackDrainGateConfig {
  bool enabled = true;
  // Device buffer quantum in samples: PipeWire's default quantum at 48 kHz is
  // 1024 samples (4096 bytes S16LE/2ch = 21,333,333 ns). The drain completes
  // once the sink has queued that much silence after stop.
  std::size_t device_quantum_samples = 1024;
};

class PlaybackDrainGate {
 public:
  PlaybackDrainGate(PlaybackController& controller, PlaybackSinkCore& core,
                    PlaybackDrainGateConfig config = {});

  // Arms fast-drain once the controller has accepted a session stop
  // (PlaybackController::explicit_stop()). Idempotent: a repeat returns false
  // and preserves the first accepted_ns. Returns false when disabled or when
  // the controller is still Running.
  bool trigger(std::uint64_t accepted_ns);

  bool triggered() const { return triggered_; }
  std::uint64_t accepted_ns() const { return accepted_ns_; }
  bool drain_complete() const;
  std::uint64_t drain_complete_ns() const;
  std::size_t quantum_bytes() const { return quantum_bytes_; }

  // One device process cycle in cutoff mode with an injectable clock: discards
  // the resident ring frames once (stale vs unwritten), zero-fills the full
  // `buffer_bytes` device buffer when `dst` is non-null, and books the silence
  // as drain_zero (never underrun/tail_zero). Returns true once queued silence
  // covers the configured device quantum; once complete, later cycles still
  // write silence into `dst` but book no extra drain_zero. Returns false before
  // trigger or while more silence is needed.
  bool drain_cycle(std::uint8_t* dst, std::size_t buffer_bytes, std::uint64_t now_ns);

 private:
  PlaybackController& controller_;
  PlaybackSinkCore& core_;
  PlaybackDrainGateConfig config_;
  std::size_t quantum_bytes_ = 0;
  bool triggered_ = false;
  std::uint64_t accepted_ns_ = 0;
  std::uint64_t drained_bytes_ = 0;
};

}  // namespace diis::audio
