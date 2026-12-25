#include "playback_controller.h"

namespace diis::audio {

PlaybackController::PlaybackController(FrameRing& staging) : staging_(staging) {}

bool PlaybackController::explicit_stop() {
  ++stop_requests_;
  if (state_ == StopState::Running) {
    state_ = StopState::StopAccepted;
    ++stop_transitions_;
  }
  return true;
}

bool PlaybackController::submit(const FrameHeader& header, const void* data, std::size_t len) {
  if (!can_submit()) return false;
  return staging_.push(header, data, len);
}

}  // namespace diis::audio
