#include "session.h"

#include <algorithm>
#include <utility>

#include "audio_frame.h"

namespace diis::asr {

AsrSession::AsrSession(IAsrEngine* engine) : engine_(engine), payload_(diis::audio::kMaxPayloadBytes) {}

AsrSession::~AsrSession() = default;

bool AsrSession::open(const std::string& session_id, std::uint64_t epoch, std::string* error) {
  if (state_ != SessionState::IDLE) {
    if (error) *error = "session already open";
    return false;
  }
  session_id_ = session_id;
  epoch_ = epoch;
  state_ = SessionState::IDLE;
  engine_->reset();
  resampler_.reset();
  return true;
}

bool AsrSession::attach_ring(diis::audio::SharedRing ring, const RingConfig& config, std::string* error) {
  if (has_ring_) {
    if (error) *error = "ring already attached";
    return false;
  }
  if (ring.region == nullptr || ring.capacity == 0) {
    if (error) *error = "invalid ring mapping";
    return false;
  }
  if (!resampler_.configure(config.initial_sample_rate, config.initial_channels, error)) return false;
  ring_config_ = config;
  ring_ = std::move(ring);
  frames_ = std::make_unique<diis::audio::FrameRing>(ring_.region, ring_.capacity);
  has_ring_ = true;
  stats_.resample_ratio = resampler_.ratio();
  return true;
}

void AsrSession::prime() {
  if (state_ == SessionState::IDLE) state_ = SessionState::PRIMED;
}

bool AsrSession::claim(const std::string& utterance_id, std::string* error) {
  if (state_ != SessionState::IDLE && state_ != SessionState::PRIMED) {
    if (error) *error = "claim requires IDLE or PRIMED";
    return false;
  }
  if (!has_ring_) {
    if (error) *error = "claim before ring attach";
    return false;
  }
  utterance_id_ = utterance_id;
  revision_ = 0;
  has_range_ = false;
  generation_pin_ = ring_config_.generation;
  range_source_id_ = ring_config_.source_id;
  range_generation_ = ring_config_.generation;
  range_start_ = 0;
  range_end_ = 0;
  engine_->reset();
  resampler_.reset();
  state_ = SessionState::CLAIMED;
  return true;
}

SessionEvent AsrSession::make_event(SessionEvent::Kind kind) const {
  SessionEvent event;
  event.kind = kind;
  event.utterance_id = utterance_id_;
  event.revision = revision_;
  event.source_id = range_source_id_;
  event.generation = range_generation_;
  event.start_sample = range_start_;
  event.end_sample = range_end_;
  event.epoch = epoch_;
  return event;
}

void AsrSession::emit_hypotheses(const std::vector<Hypothesis>& hypotheses) {
  for (const auto& hypothesis : hypotheses) {
    if (hypothesis.kind == Hypothesis::Kind::Partial) {
      auto event = make_event(SessionEvent::Kind::Partial);
      event.text = hypothesis.text;
      ++revision_;
      events_.push_back(std::move(event));
      ++stats_.partial_count;
    } else if (hypothesis.kind == Hypothesis::Kind::Final) {
      auto event = make_event(SessionEvent::Kind::Final);
      event.text = hypothesis.text;
      ++revision_;
      events_.push_back(std::move(event));
      ++stats_.final_count;
      state_ = SessionState::IDLE;
    }
  }
}

PushResult AsrSession::push(const FramePush& frame) {
  if (state_ != SessionState::CLAIMED || !frames_) {
    ++stats_.ignored_events;
    return PushResult::Ignored;
  }
  // Ring generation 0 means "accept the producer's first generation"; after
  // that frame both paths pin the data plane so stale generations are rejected.
  if (generation_pin_ == 0) generation_pin_ = frame.generation;
  if (frame.generation != generation_pin_) {
    ++stats_.rejected_stale_frames;
    return PushResult::Rejected;
  }

  diis::audio::FrameHeader header{};
  std::size_t length = 0;
  if (!frames_->pop(header, payload_.data(), payload_.size(), length)) {
    ++stats_.rejected_stale_frames;
    return PushResult::Rejected;
  }
  if (header.sequence != frame.sequence || header.generation != frame.generation ||
      length != frame.byte_length) {
    ++stats_.rejected_stale_frames;
    return PushResult::Rejected;
  }

  stats_.ring_overflows = frames_->dropped();
  // The ring advertises its initial format, but each header carries the real
  // one; reconfiguring keeps PCM16K and 48 kHz/2ch on the same data plane.
  if (header.sample_rate != static_cast<std::uint32_t>(resampler_.input_rate()) ||
      header.channels != static_cast<std::uint16_t>(resampler_.channels())) {
    if (!resampler_.configure(static_cast<int>(header.sample_rate), static_cast<int>(header.channels))) {
      ++stats_.rejected_stale_frames;
      return PushResult::Rejected;
    }
    stats_.resample_ratio = resampler_.ratio();
  }
  const int ratio = resampler_.ratio();
  const auto output = resampler_.process(payload_.data(), length);
  if (output.empty()) {
    ++stats_.rejected_stale_frames;
    return PushResult::Rejected;
  }

  const std::uint64_t start16 = frame.start_sample / static_cast<std::uint64_t>(ratio);
  const std::uint64_t end16 = frame.end_sample / static_cast<std::uint64_t>(ratio);
  if (!has_range_) {
    has_range_ = true;
    range_start_ = start16;
    range_generation_ = frame.generation;
  }
  range_end_ = std::max(range_end_, end16);

  engine_->accept(output.data(), output.size(), false);
  emit_hypotheses(engine_->take());
  return PushResult::Accepted;
}

AsrSession::FinalizeResult AsrSession::finalize(const std::string& utterance_id) {
  if (state_ != SessionState::CLAIMED || utterance_id != utterance_id_) {
    ++stats_.ignored_events;
    return FinalizeResult::Rejected;
  }
  state_ = SessionState::FINALIZING;
  engine_->accept(nullptr, 0, true);
  const auto hypotheses = engine_->take();
  emit_hypotheses(hypotheses);
  if (state_ == SessionState::IDLE) return FinalizeResult::Final;
  return FinalizeResult::Pending;
}

void AsrSession::abort_finalize() {
  if (state_ != SessionState::FINALIZING) return;
  auto event = make_event(SessionEvent::Kind::Error);
  event.error_code = "TIMEOUT";
  event.error_message = "finalize timed out; utterance discarded";
  event.retryable = true;
  events_.push_back(std::move(event));
  ++stats_.finalize_timeout_count;
  ++stats_.error_count;
  state_ = SessionState::IDLE;
}

void AsrSession::release() {
  if (state_ == SessionState::CLAIMED) state_ = SessionState::IDLE;
  utterance_id_.clear();
  has_range_ = false;
  engine_->reset();
  resampler_.reset();
}

void AsrSession::reset() {
  if (state_ == SessionState::CLOSED) return;
  state_ = SessionState::IDLE;
  utterance_id_.clear();
  has_range_ = false;
  generation_pin_ = ring_config_.generation;
  revision_ = 0;
  engine_->reset();
  resampler_.reset();
}

void AsrSession::close() {
  state_ = SessionState::CLOSED;
  utterance_id_.clear();
  has_range_ = false;
  frames_.reset();
  ring_ = diis::audio::SharedRing{};
  has_ring_ = false;
}

std::vector<SessionEvent> AsrSession::drain_events() {
  auto out = std::move(events_);
  events_.clear();
  return out;
}

}  // namespace diis::asr
