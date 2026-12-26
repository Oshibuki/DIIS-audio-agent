#include "session.h"

#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <utility>

#include "frame_ring.h"

namespace diis::tts {
namespace {

constexpr std::uint64_t kEventWake = 1;

std::uint64_t monotonic_now_ns() {
  struct timespec ts {};
  ::clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ULL + static_cast<std::uint64_t>(ts.tv_nsec);
}

// Upstream recognizes exactly these three voice tags; the session rejects them
// so a snapshot can never silently switch the bound voice (docs/20 §声线标签拦截).
bool contains_voice_tag(const std::string& text) {
  return text.find("[01]") != std::string::npos || text.find("[02]") != std::string::npos ||
      text.find("[03]") != std::string::npos;
}

}  // namespace

EngineError map_engine_error(int rc) {
  switch (rc) {
    case -15: return {"UNAVAILABLE", true};   // sink abort without a session cancel
    case -14: return {"UNAVAILABLE", false};  // invalid model
    case -1:
    case -2:
    case -4:
    case -5:
    case -8: return {"INVALID_ARGUMENT", false};  // text-shaped failures
    default: return {"UNAVAILABLE", false};       // -3, -6, -11..-13 lexicon/inference
  }
}

TtsSession::TtsSession(ITtsEngine* engine) : engine_(engine) {
  event_fd_ = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
}

TtsSession::~TtsSession() { close(); }

OpenResult TtsSession::open(const OpenParams& params, std::string& error) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (stop_) {
    error = "session closed";
    return OpenResult::Invalid;
  }
  if (opened_) {
    error = "session already open";
    return OpenResult::Invalid;
  }
  if (params.session_id.empty()) {
    error = "session_id required";
    return OpenResult::Invalid;
  }
  if (params.style < 0 || params.style > 3) {
    error = "style must be 0..3";
    return OpenResult::Invalid;
  }
  if (params.language != "zh-CN" && params.language != "en") {
    error = "language '" + params.language + "' unsupported (zh-CN, en)";
    return OpenResult::Unsupported;
  }
  // Negotiated set (ADR-020 决策 6): 16k/24k/48k mono s16le; the engine-exit
  // resampler owns the rate conversion (docs/20 §格式协商与重采样). Anything
  // else (f32le, 2ch, 32000 Hz, ...) rejects here, before any event exists,
  // so no post-open error can follow (issue #61).
  std::string resample_error;
  if (!resampler_.configure(params.sample_rate, &resample_error) || params.channels != 1 ||
      params.format != "s16le") {
    error = "unsupported format " + std::to_string(params.sample_rate) + "/" +
        std::to_string(params.channels) + "/" + params.format +
        " (negotiated set: 16000/24000/48000 mono s16le)";
    return OpenResult::Unsupported;
  }
  params_ = params;
  opened_ = true;
  return OpenResult::Ok;
}

bool TtsSession::attach_ring(diis::audio::SharedRing&& ring, std::size_t capacity,
                             std::uint64_t generation, std::string& error) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (stop_) {
    error = "session closed";
    return false;
  }
  if (ring_attached_) {
    error = "ring already attached";
    return false;
  }
  if (capacity == 0 || (capacity & (capacity - 1)) != 0) {
    error = "capacity must be a power of two";
    return false;
  }
  if (ring.region == nullptr) {
    error = "ring region is null";
    return false;
  }
  ring_ = std::move(ring);
  capacity_ = capacity;
  ring_generation_ = generation;
  ring_attached_ = true;
  worker_ = std::thread([this] {
    for (;;) {
      SegmentRequest request;
      {
        std::unique_lock<std::mutex> lock(mutex_);
        job_cv_.wait(lock, [this] { return stop_ || has_job_; });
        if (stop_) return;
        has_job_ = false;
        request = job_;
      }
      run_segment(std::move(request));
    }
  });
  return true;
}

SpeakResult TtsSession::speak(const SegmentRequest& request, std::string& error) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (stop_ || state_ == SessionState::CLOSED) {
    error = "session closed";
    return SpeakResult::Invalid;
  }
  if (!opened_) {
    error = "tts.open required";
    return SpeakResult::Invalid;
  }
  if (!ring_attached_) {
    error = "tts.ring required before tts.speak";
    return SpeakResult::Invalid;
  }
  if (request.segment_id.empty() || request.revision < 1 || request.text.empty()) {
    error = "segment_id, revision >= 1 and non-empty text are required";
    return SpeakResult::Invalid;
  }
  if (contains_voice_tag(request.text)) {
    error = "voice tags [01]/[02]/[03] are reserved and cannot appear in segment text";
    return SpeakResult::Invalid;
  }
  if (state_ == SessionState::FAILED) {
    error = "session failed";
    return SpeakResult::Invalid;
  }
  if (segment_started_ || has_job_) {
    // P5-V1 is the single-segment tracer bullet: segment queueing, the
    // revision-replacement window and end draining arrive in later slices.
    error = "only one segment per session in this slice; the queue arrives in a later P5 slice";
    return SpeakResult::Unsupported;
  }
  job_ = request;
  has_job_ = true;
  segment_started_ = true;
  speak_accepted_count_.fetch_add(1, std::memory_order_relaxed);
  return SpeakResult::Accepted;
}

void TtsSession::start_pending_job() { job_cv_.notify_all(); }

std::vector<SessionEvent> TtsSession::drain_events() {
  std::vector<SessionEvent> out;
  std::lock_guard<std::mutex> lock(mutex_);
  out.assign(events_.begin(), events_.end());
  events_.clear();
  return out;
}

SessionState TtsSession::state() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return state_;
}

SessionStats TtsSession::stats() const {
  return {speak_accepted_count_.load(std::memory_order_relaxed),
          audio_chunk_count_.load(std::memory_order_relaxed),
          bytes_published_.load(std::memory_order_relaxed),
          segment_done_count_.load(std::memory_order_relaxed),
          error_count_.load(std::memory_order_relaxed),
          ring_backpressure_count_.load(std::memory_order_relaxed)};
}

void TtsSession::close() {
  stop_ = true;
  job_cv_.notify_all();
  if (worker_.joinable()) worker_.join();
  std::lock_guard<std::mutex> lock(mutex_);
  state_ = SessionState::CLOSED;
  if (event_fd_ >= 0) {
    ::close(event_fd_);
    event_fd_ = -1;
  }
}

int TtsSession::sink_trampoline(void* user, const std::int16_t* pcm, std::size_t samples) {
  return static_cast<TtsSession*>(user)->on_pcm(pcm, samples) ? 0 : -1;
}

bool TtsSession::on_pcm(const std::int16_t* pcm, std::size_t samples) {
  if (stop_) return false;
  // Engine-native 16k mono always crosses the output resampler before chunking
  // (16k negotiation is a bit-exact pass-through, issue #61).
  const std::vector<std::int16_t> out = resampler_.process(pcm, samples);
  pending_.insert(pending_.end(), out.begin(), out.end());
  while (pending_.size() >= kChunkSamples) {
    if (!publish_chunk(kChunkSamples)) return false;
  }
  return true;
}

bool TtsSession::wait_ring_space() {
  auto* ctrl = static_cast<diis::audio::RingControl*>(ring_.region);
  while (ctrl->write_pos.load(std::memory_order_acquire) -
             ctrl->read_pos.load(std::memory_order_acquire) >=
         capacity_) {
    // No-loss data plane: synthesis pauses until the TS client consumes
    // (never drop-oldest over an unread slot, docs/20 §数据面无丢失).
    ring_backpressure_count_.fetch_add(1, std::memory_order_relaxed);
    if (stop_) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return true;
}

bool TtsSession::publish_chunk(std::size_t samples) {
  static_assert(kChunkSamples * sizeof(std::int16_t) <= diis::audio::kMaxPayloadBytes);
  if (!wait_ring_space()) return false;
  const auto bytes = static_cast<std::uint32_t>(samples * sizeof(std::int16_t));
  auto* ctrl = static_cast<diis::audio::RingControl*>(ring_.region);
  auto* slots = reinterpret_cast<diis::audio::FrameSlot*>(
      static_cast<std::uint8_t*>(ring_.region) + sizeof(diis::audio::RingControl));
  const std::uint64_t pos = ctrl->write_pos.load(std::memory_order_relaxed);
  diis::audio::FrameSlot& slot = slots[pos % capacity_];

  // Same seqlock protocol as FrameRing::push (odd=writing, even=stable).
  slot.seq.store(2 * pos + 1, std::memory_order_release);
  diis::audio::FrameHeader header{};
  header.generation = ring_generation_;
  header.sequence = chunk_index_;
  header.start_sample = sample_cursor_;
  header.end_sample = sample_cursor_ + samples;  // exclusive
  header.monotonic_timestamp_ns = monotonic_now_ns();
  header.sample_rate = static_cast<std::uint32_t>(params_.sample_rate);
  header.channels = static_cast<std::uint16_t>(params_.channels);
  header.format = diis::audio::AudioFormat::S16LE;
  header.discontinuity = false;
  header.payload_bytes = bytes;
  std::int16_t staging[kChunkSamples];
  std::copy_n(pending_.begin(), samples, staging);
  pending_.erase(pending_.begin(), pending_.begin() + static_cast<std::ptrdiff_t>(samples));
  std::memcpy(slot.payload, staging, bytes);
  slot.header = header;
  slot.seq.store(2 * pos + 2, std::memory_order_release);
  ctrl->write_pos.store(pos + 1, std::memory_order_release);

  SessionEvent event;
  event.kind = SessionEvent::Kind::AudioReady;
  event.segment_id = active_segment_id_;
  event.revision = active_revision_;
  event.chunk_index = chunk_index_;
  event.byte_length = bytes;
  event.ring_write_pos = pos + 1;
  event.epoch = params_.epoch;
  chunk_index_ += 1;
  sample_cursor_ += samples;
  audio_chunk_count_.fetch_add(1, std::memory_order_relaxed);
  bytes_published_.fetch_add(bytes, std::memory_order_relaxed);
  emit(std::move(event));
  return true;
}

void TtsSession::flush_tail() {
  if (!pending_.empty()) publish_chunk(pending_.size());
}

void TtsSession::run_segment(SegmentRequest request) {
  active_segment_id_ = request.segment_id;
  active_revision_ = request.revision;
  chunk_index_ = 0;
  sample_cursor_ = 0;
  pending_.clear();
  resampler_.reset();  // per-stream phase state, docs/20 §格式协商与重采样
  {
    std::lock_guard<std::mutex> lock(mutex_);
    state_ = SessionState::GENERATING;  // IDLE→GENERATING / COMPLETE→GENERATING
  }

  TtsSynthStats synth {};
  const int rc = engine_->synthesize(request.text, params_.style, voice_number(params_.voice_id),
                                     &TtsSession::sink_trampoline, this, &synth);
  const bool aborted = stop_.load();
  if (!aborted) {
    // End of engine stream: flush the resampler's trailing outputs (window
    // zero-extension at the stream edge, resampler.h), then chunk exactly as
    // mid-stream — full 960-sample blocks plus one actual-length tail block.
    const std::vector<std::int16_t> tail = resampler_.finish();
    pending_.insert(pending_.end(), tail.begin(), tail.end());
    while (pending_.size() >= kChunkSamples && !stop_.load()) publish_chunk(kChunkSamples);
    flush_tail();
  }
  if (aborted) return;  // cancel/close path: zero further events, no error (docs/05)

  if (rc == 0) {
    if (request.is_final) {
      // Terminal emission point: exactly one segment_done per final=true
      // snapshot, strictly after its last audio chunk (docs/20 §final 与
      // segment_done). final=false prefixes intentionally end the stream of
      // this attempt here without a terminal event (queue continuation is a
      // later slice).
      SessionEvent event;
      event.kind = SessionEvent::Kind::SegmentDone;
      event.segment_id = request.segment_id;
      event.revision = request.revision;
      event.epoch = params_.epoch;
      segment_done_count_.fetch_add(1, std::memory_order_relaxed);
      emit(std::move(event));
      std::lock_guard<std::mutex> lock(mutex_);
      state_ = SessionState::COMPLETE;
    }
    return;
  }

  const EngineError mapped = map_engine_error(rc);
  char detail[192];
  std::snprintf(detail, sizeof(detail), "engine '%s' returned %d: %s", engine_->name().c_str(), rc,
               engine_->last_error().c_str());
  SessionEvent event;
  event.kind = SessionEvent::Kind::Error;
  event.segment_id = request.segment_id;
  event.epoch = params_.epoch;
  event.error_code = mapped.code;
  event.error_message = detail;
  event.retryable = mapped.retryable;
  error_count_.fetch_add(1, std::memory_order_relaxed);
  emit(std::move(event));
  std::lock_guard<std::mutex> lock(mutex_);
  state_ = SessionState::FAILED;
}

void TtsSession::emit(SessionEvent event) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stop_) return;
    events_.push_back(std::move(event));
  }
  if (event_fd_ >= 0) {
    const std::uint64_t one = kEventWake;
    const ssize_t ignored = ::write(event_fd_, &one, sizeof(one));
    (void)ignored;
  }
}

}  // namespace diis::tts
