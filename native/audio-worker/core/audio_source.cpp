#include "audio_source.h"

namespace diis::audio {

AudioSource::AudioSource(ReconnectPolicy policy) : policy_(policy) {}

std::uint64_t AudioSource::backoff_ns(std::uint32_t attempt) const {
  std::uint64_t delay = policy_.base_backoff_ns;
  for (std::uint32_t i = 1; i < attempt; ++i) {
    if (delay >= policy_.max_backoff_ns / 2) {
      delay = policy_.max_backoff_ns;
      break;
    }
    delay *= 2;
  }
  return delay > policy_.max_backoff_ns ? policy_.max_backoff_ns : delay;
}

bool AudioSource::open(std::uint64_t /*now_ns*/) {
  if (state_ != SourceState::Closed && state_ != SourceState::Failed) return false;
  state_ = SourceState::Opening;
  return true;
}

bool AudioSource::opened(std::uint64_t now_ns) {
  if (state_ != SourceState::Opening) return false;
  state_ = SourceState::Capturing;
  ++generation_;
  if (lost_at_ns_ != 0) recovery_ns_ = now_ns - lost_at_ns_;
  attempts_ = 0;
  return true;
}

bool AudioSource::device_lost(std::uint64_t now_ns) {
  if (state_ != SourceState::Capturing) return false;
  state_ = SourceState::Recovering;
  lost_at_ns_ = now_ns;
  attempts_ = 0;
  next_attempt_ns_ = now_ns + backoff_ns(1);
  return true;
}

bool AudioSource::node_reappeared(std::uint64_t now_ns) {
  if (state_ != SourceState::Recovering) return false;
  state_ = SourceState::Capturing;
  ++generation_;
  recovery_ns_ = now_ns - lost_at_ns_;
  attempts_ = 0;
  return true;
}

bool AudioSource::tick(std::uint64_t now_ns) {
  if (state_ != SourceState::Recovering) return false;
  if (now_ns < next_attempt_ns_) return false;
  ++attempts_;
  if (attempts_ >= policy_.max_attempts) {
    state_ = SourceState::Failed;
    return true;
  }
  next_attempt_ns_ = now_ns + backoff_ns(attempts_ + 1);
  return true;
}

bool AudioSource::fail() {
  if (state_ == SourceState::Failed) return false;
  state_ = SourceState::Failed;
  return true;
}

bool AudioSource::accept(const FrameHeader& header) const {
  return state_ == SourceState::Capturing && header.generation == generation_;
}

}  // namespace diis::audio
