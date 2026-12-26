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
  start_watchdog();
  return true;
}

SpeakResult TtsSession::speak(const SegmentRequest& request, std::string& error) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (stop_ || state_ == SessionState::CLOSED) {
    error = "session closed";
    return SpeakResult::Invalid;
  }
  if (is_terminal_locked()) {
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
  // CANCELLED/FAILED already ended the stream: `end` is an idempotent no-op there
  // and must never drain or emit a terminator after a terminal (docs/20 table).
  if (is_terminal_locked()) return EndResult::Ok;
  if (submit_window_closed_) return EndResult::Ok;  // idempotent (docs/20 §tts.end)
  submit_window_closed_ = true;
  end_count_.fetch_add(1, std::memory_order_relaxed);
  // Already drained (nothing queued, no attempt inside the engine): the stream
  // ends now, from the control thread (docs/20 §tts.end — `tts.ended` closes it).
  if (!attempt_running_ && queue_.empty()) emit_ended_locked();
  return EndResult::Ok;
}

// Session-level termination (docs/20 §取消与 -15 区分映射, ADR-020 决策 4, DEC-P5-003).
// Ordering is the whole point: publish the cancel flag and drop the attempt fence
// **before** taking `mutex_`, so an in-flight `ch8_say_utf8` refuses its next Sink
// callback and returns `-15`, and `run_segment` then reads `session_cancelled_`
// under the lock and classifies it as a normal cancel (zero events, no `error`).
void TtsSession::cancel() {
  // Publish the gate first, outside `mutex_`: a worker parked inside
  // `synthesize` (or inside a ring-full wait) must refuse its next callback even
  // while this thread is still queued for the lock.
  session_cancelled_.store(true, std::memory_order_release);
  active_attempt_id_.store(0, std::memory_order_release);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!is_terminal_locked() && state_ != SessionState::CLOSED) {
      cancel_count_.fetch_add(1, std::memory_order_relaxed);  // re-entry is not a cancel
    }
    drop_queue_locked();
    // The client aborts its own queue; dropping the undispatched events here keeps
    // "resolve 后零后续 TtsEvent" true on the wire as well (docs/20 §tts.cancel).
    events_.clear();
    // The CANCELLED terminal owns the session: the watchdog must not race a
    // TIMEOUT onto the stream afterwards (docs/05 终态唯一).
    cancel_watchdog_locked();
    // docs/05: the only cancel edge is GENERATING→CANCELLED. IDLE/COMPLETE take the
    // session-close branch (docs/20 table: 无 Generation 状态迁移), and a recorded
    // terminal (CANCELLED/FAILED) is never rewritten by a cancel.
    if (state_ == SessionState::GENERATING) state_ = SessionState::CANCELLED;
    else if (state_ == SessionState::IDLE || state_ == SessionState::COMPLETE)
      state_ = SessionState::CLOSED;
    // Same lost-wakeup discipline as close(): notify under the predicate mutex.
    job_cv_.notify_all();
  }
}

void TtsSession::emit_ended_locked() {
  if (ended_emitted_ || !submit_window_closed_) return;
  // A terminal error or a cancel already ended the stream: `tts.ended` never
  // follows it (docs/05 终态唯一, docs/20 §错误、超时与恢复).
  if (is_terminal_locked()) return;
  if (stop_ || session_cancelled_.load(std::memory_order_acquire)) return;
  if (attempt_running_ || !queue_.empty()) return;
  SessionEvent event;
  event.kind = SessionEvent::Kind::Ended;
  event.epoch = params_.epoch;
  events_.push_back(std::move(event));
  ended_emitted_ = true;
  wake_event_fd();
}

void TtsSession::start_pending_job() {
  // Notify under `mutex_` so a wake cannot land between the worker's predicate
  // check and its wait and be lost (DEC-P6-001).
  std::lock_guard<std::mutex> lock(mutex_);
  job_cv_.notify_all();
}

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

bool TtsSession::ended_emitted() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return ended_emitted_;
}

void TtsSession::drop_queue_locked() {
  queue_.clear();
  for (auto& entry : segments_) entry.second.queued = false;
}

std::string TtsSession::format_engine_diagnostic(DiagKind kind, int rc_or_limit,
                                                 const char* last_error) const {
  // The engine name and raw upstream code are always safe to disclose; segment text
  // never is (docs/20 §错误、超时与恢复 — 原始负码只写脱敏诊断与 message, issue #59).
  char buf[224];
  switch (kind) {
    case DiagKind::EngineReturn:
      std::snprintf(buf, sizeof(buf), "engine '%s' returned %d -> %s: %s",
                    engine_->name().c_str(), rc_or_limit, map_engine_error(rc_or_limit).code,
                    last_error != nullptr ? last_error : "");
      break;
    case DiagKind::FirstChunkTimeout:
      std::snprintf(buf, sizeof(buf),
                    "engine '%s' first-chunk timeout: no sink callback within %d ms -> TIMEOUT",
                    engine_->name().c_str(), rc_or_limit);
      break;
    case DiagKind::InterChunkTimeout:
      std::snprintf(buf, sizeof(buf),
                    "engine '%s' inter-chunk timeout: no sink callback within %d ms -> TIMEOUT",
                    engine_->name().c_str(), rc_or_limit);
      break;
  }
  return std::string(buf);
}

SessionStats TtsSession::stats() const {
  std::lock_guard<std::mutex> lock(mutex_);
  SessionStats out;
  out.speak_accepted_count = speak_accepted_count_.load(std::memory_order_relaxed);
  out.audio_chunk_count = audio_chunk_count_.load(std::memory_order_relaxed);
  out.bytes_published = bytes_published_.load(std::memory_order_relaxed);
  out.segment_done_count = segment_done_count_.load(std::memory_order_relaxed);
  out.error_count = error_count_.load(std::memory_order_relaxed);
  out.first_chunk_timeout_count = first_chunk_timeout_count_.load(std::memory_order_relaxed);
  out.inter_chunk_timeout_count = inter_chunk_timeout_count_.load(std::memory_order_relaxed);
  out.ring_backpressure_count = ring_backpressure_count_.load(std::memory_order_relaxed);
  out.revision_replaced_count = revision_replaced_count_.load(std::memory_order_relaxed);
  out.synthesis_abort_attempt_count =
      synthesis_abort_attempt_count_.load(std::memory_order_relaxed);
  out.stale_or_discarded_chunk_count =
      stale_or_discarded_chunk_count_.load(std::memory_order_relaxed);
  out.end_count = end_count_.load(std::memory_order_relaxed);
  out.cancel_count = cancel_count_.load(std::memory_order_relaxed);
  out.sink_fault_count = sink_fault_count_.load(std::memory_order_relaxed);
  out.ignored_message_count = ignored_message_count_.load(std::memory_order_relaxed);
  out.active_segment_id = active_segment_id_;
  out.active_revision = active_revision_;
  out.active_attempt_id = active_attempt_id_.load(std::memory_order_relaxed);
  out.queued_segment_count = queue_.size();
  out.engine_name = engine_ != nullptr ? engine_->name() : std::string();
  return out;
}

void TtsSession::close() {
  {
    // Publish the predicate and notify while holding `mutex_`: the worker and the
    // watchdog evaluate their stop predicates under this same mutex, so a bare
    // notify could land in the window between the predicate check and blocking
    // and be lost, wedging the joins below with zero CPU (DEC-P6-001).
    std::lock_guard<std::mutex> lock(mutex_);
    stop_.store(true, std::memory_order_release);
    job_cv_.notify_all();
    watchdog_cv_.notify_all();
  }
  // A CI engine parked inside `synthesize` waits on a flag `stop_` does not set;
  // release it here so the join below can never wedge on teardown even if the test
  // asserted before its own releaseSinkFault() (CODING_STANDARDS §4).
  if (engine_ != nullptr) engine_->on_session_terminating();
  if (worker_.joinable()) worker_.join();
  if (watchdog_thread_.joinable()) watchdog_thread_.join();
  std::lock_guard<std::mutex> lock(mutex_);
  // Idempotent session close (docs/20 §会话层状态机映射): a recorded terminal
  // (CANCELLED/FAILED) survives the close so `tts.stats` still reports why the
  // stream ended; close() itself never dispatches an event.
  if (!is_terminal_locked())
    state_ = SessionState::CLOSED;
  drop_queue_locked();
  if (event_fd_ >= 0) {
    ::close(event_fd_);
    event_fd_ = -1;
  }
}

int TtsSession::sink_trampoline(void* user, const std::int16_t* pcm, std::size_t samples) {
  return static_cast<TtsSession*>(user)->on_pcm(pcm, samples) ? 0 : -1;
}

bool TtsSession::on_pcm(const std::int16_t* pcm, std::size_t samples) {
  // A superseded attempt (revision replacement or watchdog timeout — both drop the
  // fence) returns non-zero so the engine surfaces the upstream -15 and the worker
  // moves on (docs/20 §取消与 -15 区分).
  if (terminating() || !attempt_live()) {
    stale_or_discarded_chunk_count_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  // First PCM callback arrival closes the 3 s first-chunk window (docs/20 §首包
  // 超时 is measured to the callback *arriving*, not returning).
  {
    std::lock_guard<std::mutex> lock(mutex_);
    reset_watchdog_locked();
  }
  // Engine-native 16k mono always crosses the output resampler before chunking
  // (16k negotiation is a bit-exact pass-through, issue #61).
  const std::vector<std::int16_t> out = resampler_.process(pcm, samples);
  pending_.insert(pending_.end(), out.begin(), out.end());
  while (pending_.size() >= kChunkSamples) {
    if (!publish_chunk(kChunkSamples)) return false;
  }
  // Sink callback delivered: push the single watchdog deadline out to now+2 s
  // (docs/05 块间窗口, docs/20 §错误、超时与恢复 — the reset itself is the proof
  // that continuously arriving callbacks keep the watchdog quiet).
  {
    std::lock_guard<std::mutex> lock(mutex_);
    reset_watchdog_locked();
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
      // Cancel/close: the stream is already terminated and the queue dropped, so
      // nothing here may dispatch (docs/20 §tts.cancel — 零后续事件).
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
      attempt_running_ = true;
    }
    run_segment(std::move(request));
    {
      // `attempt_running_` drops only here: the whole `synthesize` + flush + terminal
      // window stays covered, so a concurrent `tts.end` can never interleave
      // `tts.ended` between the last audio chunk and its `segment_done`.
      std::lock_guard<std::mutex> lock(mutex_);
      attempt_running_ = false;
    }
    if (stop_ || session_cancelled_) return;
    // `tts.end` while this was the last accepted snapshot: the queue is drained,
    // so the event stream ends here (docs/20 §tts.end, issue #58).
    std::lock_guard<std::mutex> lock(mutex_);
    emit_ended_locked();
  }
}

void TtsSession::run_segment(SegmentRequest request) {
  TtsSynthStats synth {};
  {
    std::lock_guard<std::mutex> lock(mutex_);
    arm_watchdog_locked();
  }
  synth_in_flight_.store(true, std::memory_order_release);
  const int rc = engine_->synthesize(request.text, params_.style, voice_number(params_.voice_id),
                                     &TtsSession::sink_trampoline, this, &synth);
  // Cancel the watchdog the moment the call returns, ahead of taking the session
  // mutex: from here the tail-block wait is no longer the engine's to lose (issue #59).
  synth_in_flight_.store(false, std::memory_order_release);

  std::unique_lock<std::mutex> lock(mutex_);
  // `synthesize` has returned: cancel the watchdog first, then classify. The
  // deadline was last pushed by the final Sink callback, so the tail-block wait
  // was covered by this same watchdog with no separate branch (issue #59).
  cancel_watchdog_locked();
  const bool superseded = !attempt_live();
  if (auto record = segments_.find(request.segment_id); record != segments_.end()) {
    record->second.in_flight = false;
  }
  // `-15` branch 1 (docs/20 §取消与 -15 区分映射): the session cancel flag (or a
  // close) is what made the Sink refuse, so this is a normal cancellation — no
  // `error`, and the queued work is already gone.
  if (stop_ || session_cancelled_) return;  // cancel/close: zero further events (docs/05)
  // `-15` branch 2: the attempt fence was dropped by a revision replacement while
  // the session stayed alive. Discard the old attempt silently and let the worker
  // continue with the newer snapshot; this must never look like a cancellation.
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
  // One diagnostic string feeds both the terminal event's error_message and the
  // stderr line, so the sanitized form (engine name + raw upstream code + mapping,
  // never segment text) can never differ between the two sinks (docs/20 §错误、
  // 超时与恢复, issue #59).
  const std::string diagnostic =
      format_engine_diagnostic(DiagKind::EngineReturn, rc, engine_->last_error().c_str());
  SessionEvent event;
  event.kind = SessionEvent::Kind::Error;
  event.segment_id = request.segment_id;
  event.epoch = params_.epoch;
  event.error_code = mapped.code;
  event.error_message = diagnostic;
  event.retryable = mapped.retryable;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    // A session cancel that lands first owns the terminal: the error never reaches
    // the stream and is not counted (docs/05 终态唯一, docs/20 §tts.cancel).
    if (terminating()) return;
    std::fprintf(stderr, "diis-tts: segment '%s' %s\n", request.segment_id.c_str(),
                 diagnostic.c_str());
    error_count_.fetch_add(1, std::memory_order_relaxed);
    // `-15` branch 3 (docs/20 §取消与 -15 区分映射, DEC-P5-005): a non-cancel `-15` is
    // a real Sink/engine fault and is counted as such, never swallowed as a cancel.
    if (rc == -15) sink_fault_count_.fetch_add(1, std::memory_order_relaxed);
    events_.push_back(std::move(event));
    // A failed session is terminal: queued segments never run afterwards (docs/20
    // §错误、超时与恢复 — 终态唯一, 恢复由上层重开 session).
    drop_queue_locked();
    state_ = SessionState::FAILED;
  }
  wake_event_fd();
}

// ---- synth watchdog (docs/05 首包 3 s / 块间 2 s; issue #59) ------------------

void TtsSession::start_watchdog() { watchdog_thread_ = std::thread([this] { run_watchdog(); }); }

void TtsSession::arm_watchdog_locked() {
  watchdog_armed_ = true;
  watchdog_first_window_ = true;
  watchdog_deadline_ns_ = monotonic_now_ns() + kFirstChunkTimeoutMs * 1000000ULL;
  watchdog_cv_.notify_all();
}

void TtsSession::reset_watchdog_locked() {
  if (!watchdog_armed_) return;  // terminal (fire/cancel/return) already owns the attempt
  watchdog_first_window_ = false;
  watchdog_deadline_ns_ = monotonic_now_ns() + kInterChunkTimeoutMs * 1000000ULL;
  watchdog_cv_.notify_all();
}

void TtsSession::cancel_watchdog_locked() {
  if (!watchdog_armed_) return;
  watchdog_armed_ = false;
  watchdog_cv_.notify_all();
}

void TtsSession::run_watchdog() {
  std::unique_lock<std::mutex> lock(mutex_);
  for (;;) {
    if (stop_) return;
    if (!watchdog_armed_) {
      watchdog_cv_.wait(lock, [this] { return stop_ || watchdog_armed_; });
      continue;
    }
    const std::uint64_t deadline = watchdog_deadline_ns_;
    const std::uint64_t now = monotonic_now_ns();
    if (now < deadline) {
      watchdog_cv_.wait_for(lock, std::chrono::nanoseconds(deadline - now), [this, deadline] {
        return stop_ || !watchdog_armed_ || watchdog_deadline_ns_ != deadline;
      });
      continue;  // re-evaluate: the deadline may have moved (reset) or been cancelled
    }
    // Expired with the same deadline: only a live, still-running engine call can
    // be timed out. `synthesize` returning, a cancel/close, or a revision
    // replacement that dropped the fence all own the outcome, and the watchdog
    // just stands down (docs/05 终态唯一).
    if (!synth_in_flight_.load(std::memory_order_acquire) || terminating() ||
        !attempt_running_ || !attempt_live()) {
      watchdog_armed_ = false;
      continue;
    }
    fire_timeout_locked();
  }
}

void TtsSession::fire_timeout_locked() {
  const bool first_window = watchdog_first_window_;
  watchdog_armed_ = false;
  const std::uint64_t limit_ms =
      first_window ? kFirstChunkTimeoutMs : kInterChunkTimeoutMs;

  // Engine-side abort identical to the V3 cancel path: dropping the attempt fence
  // makes every later Sink callback return non-zero, so the engine surfaces -15
  // and `run_segment` discards the call via the superseded branch — no second
  // error, no late `segment_done` (docs/20 §错误、超时与恢复).
  active_attempt_id_.store(0, std::memory_order_release);

  // Same shared-diagnostic discipline as emit_error: one string for the stderr line
  // and the terminal event's error_message (docs/20 §错误、超时与恢复, issue #59).
  const std::string diagnostic = format_engine_diagnostic(
      first_window ? DiagKind::FirstChunkTimeout : DiagKind::InterChunkTimeout,
      static_cast<int>(limit_ms), nullptr);
  std::fprintf(stderr, "diis-tts: segment '%s' %s\n", active_segment_id_.c_str(),
               diagnostic.c_str());

  SessionEvent event;
  event.kind = SessionEvent::Kind::Error;
  event.segment_id = active_segment_id_;
  event.revision = active_revision_;
  event.epoch = params_.epoch;
  event.error_code = "TIMEOUT";
  event.error_message = diagnostic;
  event.retryable = true;  // docs/20 §错误、超时与恢复: TIMEOUT retryable:true
  error_count_.fetch_add(1, std::memory_order_relaxed);
  (first_window ? first_chunk_timeout_count_ : inter_chunk_timeout_count_)
      .fetch_add(1, std::memory_order_relaxed);
  events_.push_back(std::move(event));
  // Same FAILED terminal discipline as emit_error: the queue is dropped so no
  // queued segment ever runs behind the timeout (docs/05 终态唯一).
  drop_queue_locked();
  state_ = SessionState::FAILED;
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
