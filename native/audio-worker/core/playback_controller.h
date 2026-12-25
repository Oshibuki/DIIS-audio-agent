#pragma once

#include <cstddef>
#include <cstdint>

#include "audio_frame.h"
#include "frame_ring.h"

namespace diis::audio {

enum class StopState { Running, StopAccepted };

// Minimal playback staging (2 s ring) plus the explicit-stop kernel. Stop means
// "accepted", not physical silence: no claim about the speaker is made
// (ADR-013, P6 owns the Web console and P7 owns delivery settlement).
class PlaybackController {
 public:
  explicit PlaybackController(FrameRing& staging);

  // Idempotent: returns true on every call, transitions once.
  bool explicit_stop();
  bool submit(const FrameHeader& header, const void* data, std::size_t len);

  StopState stop_state() const { return state_; }
  bool can_submit() const { return state_ == StopState::Running; }
  std::uint64_t stop_requests() const { return stop_requests_; }
  std::uint64_t stop_transitions() const { return stop_transitions_; }

 private:
  FrameRing& staging_;
  StopState state_ = StopState::Running;
  std::uint64_t stop_requests_ = 0;
  std::uint64_t stop_transitions_ = 0;
};

}  // namespace diis::audio
