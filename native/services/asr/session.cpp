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
  utterance_id_.clear();
  finalized_utterance_id_.clear();
  revision_ = 0;
  clear_pre_roll();
  pending_discontinuity_ = false;
  has_last_frame_ = false;
  last_dropped_ = 0;
  has_range_ = false;
  range_start_ = 0;
  range_end_ = 0;
  events_.clear();
  stats_ = SessionStats{};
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
  last_dropped_ = frames_->dropped();
  stats_.resample_ratio = resampler_.ratio();
  return true;
}

void AsrSession::clear_pre_roll() {
  pre_roll_.clear();
  pre_roll_samples_ = 0;
}

void AsrSession::trim_pre_roll() {
  while (!pre_roll_.empty() &&
         (pre_roll_.size() > kPreRollFrames ||
          (pre_roll_.size() > 1 && pre_roll_samples_ > kPreRollSamples))) {
    pre_roll_samples_ -= pre_roll_.front().pcm.size();
    pre_roll_.pop_front();
  }
}

void AsrSession::ingest_pre_roll(std::vector<std::int16_t> pcm,
                                 const diis::audio::FrameHeader& header) {
  if (pcm.empty()) return;
  const int ratio = resampler_.ratio();
  if (ratio <= 0) return;
  PrimedFrame frame;
  frame.start_sample = header.start_sample / static_cast<std::uint64_t>(ratio);
  frame.end_sample = header.end_sample / static_cast<std::uint64_t>(ratio);
  frame.generation = header.generation;
  frame.source_id = ring_config_.source_id;
  pre_roll_samples_ += pcm.size();
  frame.pcm = std::move(pcm);
  pre_roll_.push_back(std::move(frame));
  trim_pre_roll();
}

void AsrSession::replay_pre_roll() {
  if (pre_roll_.empty()) return;
  has_range_ = true;
  range_source_id_ = pre_roll_.front().source_id;
  range_generation_ = pre_roll_.front().generation;
  range_start_ = pre_roll_.front().start_sample;
  range_end_ = pre_roll_.back().end_sample;
  for (const auto& frame : pre_roll_) {
    engine_->accept(frame.pcm.data(), frame.pcm.size(), false);
  }
  // Pre-roll is context for the utterance, not output produced before claim.
  engine_->take();
  clear_pre_roll();
}

PrimeResult AsrSession::prime(std::size_t ingest_frames, std::string* error,
                              std::optional<std::uint64_t> expected_start,
                              std::optional<std::uint64_t> expected_end) {
  if (state_ != SessionState::IDLE && state_ != SessionState::PRIMED) {
    ++stats_.ignored_events;
    return PrimeResult::Ignored;
  }
  if (!has_ring_) {
    if (error) *error = "prime before ring attach";
    return PrimeResult::Invalid;
  }
  if (ingest_frames > 0 && frames_->size() < ingest_frames) {
    if (error) *error = "prime requested more frames than the ring holds";
    return PrimeResult::Invalid;
  }
  engine_->reset();
  resampler_.reset();
  clear_pre_roll();
  pending_discontinuity_ = false;
  has_last_frame_ = false;
  has_range_ = false;
  range_start_ = 0;
  range_end_ = 0;
  revision_ = 0;
  utterance_id_.clear();
  finalized_utterance_id_.clear();
  generation_pin_ = ring_config_.generation;
  state_ = SessionState::PRIMED;

  for (std::size_t i = 0; i < ingest_frames; ++i) {
    diis::audio::FrameHeader header{};
    std::vector<std::int16_t> pcm;
    if (pop_ring_frame(header, pcm, nullptr, error) != FrameResult::Ok) {
      clear_pre_roll();
      state_ = SessionState::IDLE;
      return PrimeResult::Invalid;
    }
    if ((i == 0 && expected_start && header.start_sample != *expected_start) ||
        (i + 1 == ingest_frames && expected_end && header.end_sample != *expected_end)) {
      clear_pre_roll();
      state_ = SessionState::IDLE;
      if (error) *error = "prime window does not match the ring frames";
      return PrimeResult::Invalid;
    }
    ingest_pre_roll(std::move(pcm), header);
  }
  return PrimeResult::Primed;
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
  const bool from_primed = state_ == SessionState::PRIMED;
  utterance_id_ = utterance_id;
  finalized_utterance_id_.clear();
  revision_ = 0;
  has_range_ = false;
  range_source_id_ = ring_config_.source_id;
  range_generation_ = ring_config_.generation;
  range_start_ = 0;
  range_end_ = 0;
  if (from_primed) {
    // Keep the engine and resampler continuity built up by the pre-roll.
    replay_pre_roll();
  } else {
    engine_->reset();
    resampler_.reset();
    generation_pin_ = ring_config_.generation;
    clear_pre_roll();
    has_last_frame_ = false;
    pending_discontinuity_ = false;
    // Drops while no utterance owned the ring are not this utterance's gap.
    if (frames_) last_dropped_ = frames_->dropped();
  }
  state_ = SessionState::CLAIMED;
  return true;
}

AsrSession::FrameResult AsrSession::pop_ring_frame(diis::audio::FrameHeader& header,
                                                   std::vector<std::int16_t>& pcm16,
                                                   const FramePush* meta, std::string* error) {
  if (!frames_) {
    if (error) *error = "ring not attached";
    ++stats_.rejected_stale_frames;
    return FrameResult::NoFrame;
  }
  std::size_t length = 0;
  if (!frames_->pop(header, payload_.data(), payload_.size(), length)) {
    if (error) *error = "no frame available in ring";
    ++stats_.rejected_stale_frames;
    return FrameResult::NoFrame;
  }
  if (meta != nullptr && (header.sequence != meta->sequence ||
                          header.generation != meta->generation ||
                          length != meta->byte_length)) {
    if (error) *error = "control metadata does not match ring frame";
    ++stats_.rejected_stale_frames;
    return FrameResult::MetadataMismatch;
  }
  // Ring generation 0 means "accept the producer's first generation"; after
  // that frame both paths pin the data plane so stale generations are rejected.
  if (generation_pin_ == 0) generation_pin_ = header.generation;
  if (header.generation != generation_pin_) {
    if (error) *error = "stale generation";
    ++stats_.rejected_stale_frames;
    return FrameResult::StaleGeneration;
  }

  const std::uint64_t dropped = frames_->dropped();
  bool gap = header.discontinuity || (meta != nullptr && meta->discontinuity);
  if (dropped > last_dropped_) {
    stats_.ring_overflows = dropped;
    last_dropped_ = dropped;
    gap = true;
  }
  if (has_last_frame_ && header.generation == last_generation_ &&
      header.sequence != last_sequence_ + 1) {
    gap = true;
  }
  if (gap) {
    ++stats_.discontinuity_count;
    pending_discontinuity_ = true;
  }
  has_last_frame_ = true;
  last_sequence_ = header.sequence;
  last_generation_ = header.generation;

  // The ring advertises its initial format, but each header carries the real
  // one; reconfiguring keeps PCM16K and 48 kHz/2ch on the same data plane.
  if (header.sample_rate != static_cast<std::uint32_t>(resampler_.input_rate()) ||
      header.channels != static_cast<std::uint16_t>(resampler_.channels())) {
    if (!resampler_.configure(static_cast<int>(header.sample_rate),
                              static_cast<int>(header.channels))) {
      if (error) *error = "unsupported frame format";
      ++stats_.rejected_stale_frames;
      return FrameResult::InvalidFormat;
    }
    stats_.resample_ratio = resampler_.ratio();
  }
  pcm16 = resampler_.process(payload_.data(), length);
  if (pcm16.empty()) {
    if (error) *error = "frame produced no samples";
    ++stats_.rejected_stale_frames;
    return FrameResult::InvalidFormat;
  }
  return FrameResult::Ok;
}

PushResult AsrSession::push(const FramePush& frame) {
  if (frame.has_epoch && frame.epoch != epoch_) {
    ++stats_.rejected_stale_epochs;
    return PushResult::StaleEpoch;
  }
  if (frame.backpressure) ++stats_.backpressure_count;

  if (state_ == SessionState::PRIMED) {
    diis::audio::FrameHeader header{};
    std::vector<std::int16_t> pcm;
    std::string error;
    const FrameResult result = pop_ring_frame(header, pcm, &frame, &error);
    if (result != FrameResult::Ok) {
      return result == FrameResult::StaleGeneration ? PushResult::StaleGeneration
                                                    : PushResult::Invalid;
    }
    ingest_pre_roll(std::move(pcm), header);
    return PushResult::Accepted;
  }
  if (state_ != SessionState::CLAIMED || !frames_) {
    ++stats_.ignored_events;
    // The producer still wrote this frame; consume it so it cannot leak into
    // the next utterance.
    discard_ring_frame();
    return PushResult::Ignored;
  }

  diis::audio::FrameHeader header{};
  std::vector<std::int16_t> pcm;
  std::string error;
  const FrameResult result = pop_ring_frame(header, pcm, &frame, &error);
  if (result != FrameResult::Ok) {
    return result == FrameResult::StaleGeneration ? PushResult::StaleGeneration
                                                  : PushResult::Invalid;
  }

  const int ratio = resampler_.ratio();
  const std::uint64_t start16 = header.start_sample / static_cast<std::uint64_t>(ratio);
  const std::uint64_t end16 = header.end_sample / static_cast<std::uint64_t>(ratio);
  if (!has_range_) {
    has_range_ = true;
    range_start_ = start16;
    range_source_id_ = ring_config_.source_id;
    range_generation_ = header.generation;
  }
  range_end_ = std::max(range_end_, end16);

  engine_->accept(pcm.data(), pcm.size(), false);
  emit_hypotheses(engine_->take());
  return PushResult::Accepted;
}

SessionEvent AsrSession::make_event(SessionEvent::Kind kind) {
  SessionEvent event;
  event.kind = kind;
  event.utterance_id = utterance_id_;
  event.revision = revision_;
  event.source_id = range_source_id_;
  event.generation = range_generation_;
  event.start_sample = range_start_;
  event.end_sample = range_end_;
  event.epoch = epoch_;
  event.discontinuity = pending_discontinuity_;
  pending_discontinuity_ = false;
  return event;
}

void AsrSession::emit_hypotheses(const std::vector<Hypothesis>& hypotheses) {
  for (const auto& hypothesis : hypotheses) {
    // Never emit a hypothesis after a terminal event moved the session to IDLE.
    if (state_ != SessionState::CLAIMED && state_ != SessionState::FINALIZING) break;
    if (hypothesis.kind == Hypothesis::Kind::Partial) {
      auto event = make_event(SessionEvent::Kind::Partial);
      event.text = hypothesis.text;
      ++revision_;
      events_.push_back(std::move(event));
      ++stats_.partial_count;
    } else if (hypothesis.kind == Hypothesis::Kind::Final ||
               hypothesis.kind == Hypothesis::Kind::Endpoint) {
      auto event = make_event(SessionEvent::Kind::Final);
      event.text = hypothesis.text;
      ++revision_;
      events_.push_back(std::move(event));
      ++stats_.final_count;
      finalized_utterance_id_ = utterance_id_;
      state_ = SessionState::IDLE;
      // A final is terminal for the utterance; never emit later hypotheses.
      break;
    }
  }
}

AsrSession::FinalizeResult AsrSession::finalize(const std::string& utterance_id) {
  // Endpoint final already won the race for this utterance: complete the late
  // session-layer finalize idempotently without emitting a second final.
  if (state_ == SessionState::IDLE && !utterance_id.empty() &&
      utterance_id == utterance_id_ && utterance_id == finalized_utterance_id_) {
    return FinalizeResult::Final;
  }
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
  // The utterance is discarded: drop any engine hypotheses it left behind so a
  // later push cannot surface a late final for it.
  engine_->reset();
  resampler_.reset();
  state_ = SessionState::IDLE;
}

bool AsrSession::release(const std::string& utterance_id) {
  if (state_ != SessionState::CLAIMED || utterance_id != utterance_id_) {
    ++stats_.ignored_events;
    return false;
  }
  state_ = SessionState::IDLE;
  utterance_id_.clear();
  finalized_utterance_id_.clear();
  revision_ = 0;
  has_range_ = false;
  range_start_ = 0;
  range_end_ = 0;
  clear_pre_roll();
  pending_discontinuity_ = false;
  has_last_frame_ = false;
  generation_pin_ = ring_config_.generation;
  engine_->reset();
  resampler_.reset();
  return true;
}

void AsrSession::discard_ring_frame() {
  if (!frames_) return;
  diis::audio::FrameHeader header{};
  std::size_t length = 0;
  frames_->pop(header, payload_.data(), payload_.size(), length);
}

void AsrSession::drain_ring() {
  if (!frames_) return;
  diis::audio::FrameHeader header{};
  std::size_t length = 0;
  while (frames_->pop(header, payload_.data(), payload_.size(), length)) {
  }
  last_dropped_ = frames_->dropped();
}

void AsrSession::reset() {
  if (state_ == SessionState::CLOSED) return;
  state_ = SessionState::IDLE;
  utterance_id_.clear();
  finalized_utterance_id_.clear();
  revision_ = 0;
  has_range_ = false;
  range_start_ = 0;
  range_end_ = 0;
  clear_pre_roll();
  pending_discontinuity_ = false;
  has_last_frame_ = false;
  generation_pin_ = ring_config_.generation;
  drain_ring();
  engine_->reset();
  resampler_.reset();
  events_.clear();
}

void AsrSession::close() {
  if (state_ == SessionState::CLOSED) return;
  state_ = SessionState::CLOSED;
  utterance_id_.clear();
  revision_ = 0;
  has_range_ = false;
  clear_pre_roll();
  pending_discontinuity_ = false;
  has_last_frame_ = false;
  events_.clear();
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
