#include "playback_drain_gate.h"

#include <cstring>

#include "constants.h"

namespace diis::audio {

PlaybackDrainGate::PlaybackDrainGate(PlaybackController& controller,
                                     PlaybackSinkCore& core,
                                     PlaybackDrainGateConfig config)
    : controller_(controller), core_(core), config_(config) {
  const std::size_t quantum_samples =
      config_.device_quantum_samples == 0 ? 1 : config_.device_quantum_samples;
  quantum_bytes_ = quantum_samples * kChannels * kBytesPerSample;
}

bool PlaybackDrainGate::trigger(std::uint64_t accepted_ns) {
  if (!config_.enabled || triggered_) return false;
  if (controller_.stop_state() != StopState::StopAccepted) return false;
  core_.request_cutoff();
  accepted_ns_ = accepted_ns;
  triggered_ = true;
  return true;
}

bool PlaybackDrainGate::drain_complete() const { return core_.drain_complete(); }

std::uint64_t PlaybackDrainGate::drain_complete_ns() const {
  return core_.drain_complete_ns();
}

bool PlaybackDrainGate::drain_cycle(std::uint8_t* dst, std::size_t buffer_bytes,
                                    std::uint64_t now_ns) {
  if (!triggered_) return false;
  if (core_.drain_complete()) {
    // Device still consumes zero-filled buffers until stop() lands; no
    // additional accounting after the drain completed.
    if (dst && buffer_bytes > 0) std::memset(dst, 0, buffer_bytes);
    return true;
  }
  // Consumer-side activation (idempotent): stops ring consumption and
  // classifies resident frames as stale vs discarded_unwritten, no ledger row.
  core_.activate_cutoff();
  if (buffer_bytes > 0) {
    if (dst) std::memset(dst, 0, buffer_bytes);
    core_.record_drain_zero(buffer_bytes);
    drained_bytes_ += buffer_bytes;
  }
  if (drained_bytes_ >= quantum_bytes_) {
    core_.mark_drain_complete(now_ns);
    return true;
  }
  return false;
}

}  // namespace diis::audio
