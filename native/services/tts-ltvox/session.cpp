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
  return static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ULL +
      static_cast<std::uint64_t>(ts.tv_nsec);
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

bool voice_supported(const std::string& voice_id) {
  return voice_id == "ltvox-01" || voice_id == "ltvox-02" || voice_id == "ltvox-03";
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
  // LtVox ships exactly three voices (01 male, 02/03 female). Refusing an unknown
  // id here stops it from silently borrowing voice 01 (docs/20 §参数校验边界,
  // DEC-P5-001); `voice_number` keeps its mapping-only fallback.
  if (!voice_supported(params.voice_id)) {
    error = "voice_id '" + params.voice_id +
        "' not in the supported set (ltvox-01, ltvox-02, ltvox-03)";
    return OpenResult::Unsupported;
  }
  if (params.language != "zh-CN" && params.language != "en") {
    error = "language '" + params.language + "' unsupported (zh-CN, en)";
    return OpenResult::Unsupported;
  }
  // Negotiated set (ADR-020 决策 6): 16k/24k/48k mono s16le; the engine-exit
  // resampler owns the rate conversion (docs/20 §格式协商与重采样). Anything else
  // (f32le, 2ch, 32000 Hz, ...) rejects here, before any event exists, so no
  // post-open error can follow (issue #61).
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
  worker_ = std::thread([this] { run_queue(); });
  return true;
}

SpeakResult TtsSession::speak(const SegmentRequest& request, std::string& error) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (stop_ || state_ == SessionState::CLOSED) {
    error = "session closed";
    return SpeakResult::Invalid;
  }
  if (state_ == SessionState::FAILED || state_ == SessionState::CANCELLED) {
    error = state_ == SessionState::FAILED ? "session failed" : "session cancelled";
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
  if (submit_window_closed_) {
    error = "tts.end already called; the submit window is closed";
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

  // Attempt ids strictly increase per session, whether the client supplied one
  // or the service allocated the next value.
  const std::uint64_t attempt = request.attempt_id != 0 ? request.attempt_id : last_attempt_id_ + 1;
  if (attempt <= last_attempt_id_) {
    error = "attempt_id " + std::to_string(attempt) +
        " must exceed the last accepted attempt_id " + std::to_string(last_attempt_id_);
    return SpeakResult::Invalid;
  }
  const auto existing = segments_.find(request.segment_id);
  if (existing == segments_.end()) {
    // Different segment_id: FIFO by arrival, no preemption (docs/20 §段队列).
    SegmentRecord& record = segments_[request.segment_id];
    record.revision = request.revision;
    record.text = request.text;
    record.is_final = request.is_final;
    record.attempt_id = attempt;
    record.queued = true;
    queue_.push_back(request.segment_id);
    last_attempt_id_ = attempt;
    speak_accepted_count_.fetch_add(1, std::memory_order_relaxed);
    if (state_ == SessionState::IDLE || state_ == SessionState::COMPLETE) {
      state_ = SessionState::GENERATING;  // IDLE/COMPLETE → GENERATING on accept
    }
    return SpeakResult::Accepted;
  }

  // Same segment_id: `text` is a full snapshot, so a newer revision may replace
  // the old one only while nothing of it reached the event stream (DEC-P5-003).
  SegmentRecord& record = existing->second;
  if (record.done) {
    error = "segment '" + request.segment_id + "' already finalized with final=true";
    return SpeakResult::Invalid;
  }
  if (request.revision <= record.revision) {
    error = "revision " + std::to_string(request.revision) +
        " must exceed the last accepted revision " + std::to_string(record.revision) +
        " for segment '" + request.segment_id + "'";
    return SpeakResult::Invalid;
  }
  if (record.audio_emitted) {
    error = "revision window closed: segment '" + request.segment_id +
            "' already emitted audio at revision " + std::to_string(record.revision);
    return SpeakResult::Invalid;
  }

  // Dropping this attempt's fence is what guarantees zero commits: it stops the
  // call from committing another block OR its terminal event, even in the window
  // after it left `synthesize` but before it reached the terminal. Only the fence
  // that actually belongs to this segment is dropped, so a queued replacement
  // never disturbs the segment the worker is running (docs/20 §单 worker 串行).
  const bool was_in_flight = record.in_flight;
  if (active_attempt_id_.load(std::memory_order_acquire) == record.attempt_id) {
    active_attempt_id_.store(0, std::memory_order_release);
    if (was_in_flight) {
      // In-flight replacement: the running call's remaining sink callbacks are
      // discarded and the new snapshot runs next. Internal `GENERATING →
      // GENERATING` abort, never a session cancel (DEC-P5-003).
      synthesis_abort_attempt_count_.fetch_add(1, std::memory_order_relaxed);
    }
  }

  record.revision = request.revision;
  record.text = request.text;
  record.is_final = request.is_final;
  record.attempt_id = attempt;  // the replacement owns the new fence
  record.in_flight = false;
  revision_replaced_count_.fetch_add(1, std::memory_order_relaxed);
  speak_accepted_count_.fetch_add(1, std::memory_order_relaxed);
  last_attempt_id_ = attempt;
  if (!record.queued) {
    record.queued = true;
    // A replacement that displaced a running call runs next; otherwise the new
    // snapshot joins the tail so plain FIFO arrival order still holds.
    if (was_in_flight) queue_.push_front(request.segment_id);
    else queue_.push_back(request.segment_id);
  }
  return SpeakResult::Accepted;
}

EndResult TtsSession::end(std::string& error) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (stop_ || state_ == SessionState::CLOSED) {
    error = "session closed";
    return EndResult::Invalid;
  }
  if (submit_window_closed_) return EndResult::Ok;  // idempotent (docs/20 §tts.end)
  submit_window_closed_ = true;
  end_count_.fetch_add(1, std::memory_order_relaxed);
  return EndResult::Ok;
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
  std::lock_guard<std::mutex> lock(mutex_);
  SessionStats out;
  out.speak_accepted_count = speak_accepted_count_.load(std::memory_order_relaxed);
  out.audio_chunk_count = audio_chunk_count_.load(std::memory_order_relaxed);
  out.bytes_published = bytes_published_.load(std::memory_order_relaxed);
  out.segment_done_count = segment_done_count_.load(std::memory_order_relaxed);
  out.error_count = error_count_.load(std::memory_order_relaxed);
  out.ring_backpressure_count = ring_backpressure_count_.load(std::memory_order_relaxed);
  out.revision_replaced_count = revision_replaced_count_.load(std::memory_order_relaxed);
  out.synthesis_abort_attempt_count =
      synthesis_abort_attempt_count_.load(std::memory_order_relaxed);
  out.stale_or_discarded_chunk_count =
      stale_or_discarded_chunk_count_.load(std::memory_order_relaxed);
  out.end_count = end_count_.load(std::memory_order_relaxed);
  out.active_segment_id = active_segment_id_;
  out.active_revision = active_revision_;
  out.active_attempt_id = active_attempt_id_.load(std::memory_order_relaxed);
  out.queued_segment_count = queue_.size();
  out.engine_name = engine_ != nullptr ? engine_->name() : std::string();
  return out;
}

void TtsSession::close() {
  stop_ = true;
  job_cv_.notify_all();
  if (worker_.joinable()) worker_.join();
  std::lock_guard<std::mutex> lock(mutex_);
  state_ = SessionState::CLOSED;
  queue_.clear();
  for (auto& entry : segments_) entry.second.queued = false;
  if (event_fd_ >= 0) {
    ::close(event_fd_);
    event_fd_ = -1;
  }
}

int TtsSession::sink_trampoline(void* user, const std::int16_t* pcm, std::size_t samples) {
  return static_cast<TtsSession*>(user)->on_pcm(pcm, samples) ? 0 : -1;
}

bool TtsSession::on_pcm(const std::int16_t* pcm, std::size_t samples) {
  // A superseded attempt returns non-zero so the engine surfaces the upstream
  // -15 and the worker moves on (docs/20 §取消与 -15 区分).
  if (terminating() || !attempt_live()) {
    stale_or_discarded_chunk_count_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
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
    if (terminating() || !attempt_live()) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return true;
}

bool TtsSession::publish_chunk(std::size_t samples) {
  static_assert(kChunkSamples * sizeof(std::int16_t) <= diis::audio::kMaxPayloadBytes);
  if (!wait_ring_space()) return false;

  // The slot write, the revision-window flag and the announcement share one
  // critical section with speak(): a replacement can therefore never slip in
  // after a chunk reached the ring but before its tts.audio_ready was queued
  // (that would desync the client's read cursor, docs/20 §数据面无丢失).
  std::lock_guard<std::mutex> lock(mutex_);
  if (terminating() || !attempt_live()) {
    stale_or_discarded_chunk_count_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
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

  // Commit point for the revision window: from here this segment is frozen.
  const auto record = segments_.find(active_segment_id_);
  if (record != segments_.end()) record->second.audio_emitted = true;
  events_.push_back(std::move(event));
  wake_event_fd();
  return true;
}

void TtsSession::flush_tail() {
  if (!pending_.empty()) publish_chunk(pending_.size());
}

void TtsSession::finish_stream() {
  // End of engine stream: flush the resampler's trailing outputs (window
  // zero-extension at the stream edge, resampler.h), then chunk exactly as
  // mid-stream — full blocks plus one actual-length tail block (issue #61).
  const std::vector<std::int16_t> tail = resampler_.finish();
  pending_.insert(pending_.end(), tail.begin(), tail.end());
  while (pending_.size() >= kChunkSamples && !terminating() && attempt_live()) {
    if (!publish_chunk(kChunkSamples)) break;
  }
  if (!terminating() && attempt_live()) flush_tail();
}

void TtsSession::run_queue() {
  for (;;) {
    SegmentRequest request;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      job_cv_.wait(lock, [this] {
        return stop_.load() || session_cancelled_.load() || !queue_.empty();
      });
      if (stop_ || session_cancelled_ || queue_.empty()) return;
      const std::string segment_id = queue_.front();
      queue_.pop_front();
      SegmentRecord& record = segments_[segment_id];
      record.queued = false;
      record.in_flight = true;
      request.segment_id = segment_id;
      request.revision = record.revision;
      request.text = record.text;
      request.is_final = record.is_final;
      request.attempt_id = record.attempt_id;
      running_attempt_id_ = record.attempt_id;
      active_attempt_id_.store(record.attempt_id, std::memory_order_release);
      active_segment_id_ = segment_id;
      active_revision_ = record.revision;
      chunk_index_ = 0;
      sample_cursor_ = 0;
      pending_.clear();
      resampler_.reset();  // per-stream phase state, docs/20 §格式协商与重采样
      state_ = SessionState::GENERATING;  // IDLE/COMPLETE → GENERATING on dispatch
    }
    run_segment(std::move(request));
    if (stop_ || session_cancelled_) return;
  }
}

void TtsSession::run_segment(SegmentRequest request) {
  TtsSynthStats synth {};
  const int rc = engine_->synthesize(request.text, params_.style, voice_number(params_.voice_id),
                                     &TtsSession::sink_trampoline, this, &synth);

  std::unique_lock<std::mutex> lock(mutex_);
  const bool superseded = !attempt_live();
  if (auto record = segments_.find(request.segment_id); record != segments_.end()) {
    record->second.in_flight = false;
  }
  if (stop_ || session_cancelled_) return;  // cancel/close: zero further events (docs/05)
  if (superseded) {
    // Revision replacement: the old attempt's remaining audio and its completion
    // event are discarded silently (zero commits) and the queue continues with
    // the newer snapshot (docs/20 §提交语义统一性说明, DEC-P5-003).
    pending_.clear();
    active_attempt_id_.store(0, std::memory_order_release);
    return;
  }
  lock.unlock();

  if (rc != 0) {
    emit_error(request, rc);
    return;
  }

  finish_stream();

  lock.lock();
  // Terminal emission point: exactly one segment_done per final=true snapshot,
  // strictly after its last audio chunk. final=false ends the attempt without a
  // terminal event, and a successor still queued keeps the session GENERATING
  // (docs/20 §final 与 segment_done).
  if (terminating() || !attempt_live() || !request.is_final) return;
  if (auto record = segments_.find(request.segment_id);
      record != segments_.end() && record->second.done) {
    return;  // terminal already committed for this segment (docs/05 终态唯一)
  }
  SessionEvent event;
  event.kind = SessionEvent::Kind::SegmentDone;
  event.segment_id = request.segment_id;
  event.revision = request.revision;
  event.epoch = params_.epoch;
  segment_done_count_.fetch_add(1, std::memory_order_relaxed);
  segments_[request.segment_id].done = true;
  events_.push_back(std::move(event));
  wake_event_fd();
  if (queue_.empty()) state_ = SessionState::COMPLETE;
}

void TtsSession::emit_error(const SegmentRequest& request, int rc) {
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
  // A failed session is terminal: queued segments never run afterwards (docs/20
  // §错误、超时与恢复 — 终态唯一, 恢复由上层重开 session).
  queue_.clear();
  for (auto& entry : segments_) entry.second.queued = false;
  state_ = SessionState::FAILED;
}

void TtsSession::emit(SessionEvent event) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stop_) return;
    events_.push_back(std::move(event));
  }
  wake_event_fd();
}

void TtsSession::wake_event_fd() {
  if (event_fd_ >= 0) {
    const std::uint64_t one = kEventWake;
    const ssize_t ignored = ::write(event_fd_, &one, sizeof(one));
    (void)ignored;
  }
}

}  // namespace diis::tts
