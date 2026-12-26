#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "engine.h"
#include "resampler.h"
#include "shared_ring.h"

namespace diis::tts {

// docs/05 TTS Generation states plus session CLOSED. P5-V2 drives
// IDLE→GENERATING→COMPLETE/FAILED with the queued-segment edges
// (GENERATING→GENERATING on revision replacement or the next queued segment);
// `cancel()` adds the session-level GENERATING→CANCELLED edge (issue #58) and
// takes the session-close branch (CLOSED) from every other state, because the
// frozen graph has no cancel edge out of IDLE/COMPLETE (docs/20 §会话层状态机映射).
enum class SessionState { IDLE, GENERATING, COMPLETE, CANCELLED, FAILED, CLOSED };

enum class OpenResult { Ok, Invalid, Unsupported };

// Every reject this slice produces is a parameter or contract violation, so the
// wire code is always INVALID_ARGUMENT (docs/20 §tts.speak); the V1
// single-segment `UNSUPPORTED` placeholder retired together with the queue.
enum class SpeakResult { Accepted, Invalid };

enum class EndResult { Ok, Invalid };

struct OpenParams {
  std::string session_id;
  std::uint64_t epoch = 0;
  std::string voice_id = "ltvox-01";
  int style = 1;
  std::string language = "zh-CN";
  int sample_rate = kEngineNativeSampleRate;
  int channels = 1;
  std::string format = "s16le";
};

struct SegmentRequest {
  std::string segment_id;
  std::uint64_t revision = 0;
  std::string text;
  bool is_final = false;
  // Optional client-generated attempt handle (docs/20 §tts.speak). 0 means the
  // service allocates the next id itself. Either way ids strictly increase per
  // session and the newest one is the only attempt allowed to commit (docs/20
  // §单 worker 串行与在途句柄); `tts.stats.active_attempt_id` reports it.
  std::uint64_t attempt_id = 0;
};

struct SessionEvent {
  // `Ended` is the control-plane `tts.ended` stream terminator (docs/20 §tts.end);
  // it is not one of the three frozen `TtsEvent` variants the TS client exposes.
  enum class Kind { AudioReady, SegmentDone, Error, Ended };
  Kind kind = Kind::AudioReady;
  std::string segment_id;
  std::uint64_t revision = 0;
  std::uint64_t chunk_index = 0;
  std::uint64_t byte_length = 0;
  std::uint64_t ring_write_pos = 0;
  std::uint64_t epoch = 0;
  std::string error_code;
  std::string error_message;
  bool retryable = false;
};

struct SessionStats {
  std::uint64_t speak_accepted_count = 0;
  std::uint64_t audio_chunk_count = 0;
  std::uint64_t bytes_published = 0;
  std::uint64_t segment_done_count = 0;
  std::uint64_t error_count = 0;
  // Watchdog firings per window (issue #59, docs/20 §诊断指标): 首包 3 s / 块间 2 s
  // (docs/05 frozen values).
  std::uint64_t first_chunk_timeout_count = 0;
  std::uint64_t inter_chunk_timeout_count = 0;
  std::uint64_t ring_backpressure_count = 0;
  std::uint64_t revision_replaced_count = 0;
  std::uint64_t synthesis_abort_attempt_count = 0;
  std::uint64_t stale_or_discarded_chunk_count = 0;
  std::uint64_t end_count = 0;
  std::uint64_t cancel_count = 0;
  // Upstream `-15` classified as a real Sink/engine fault (session cancel flag not
  // set, attempt fence still live) — docs/20 §诊断指标 `sink_fault_count`.
  std::uint64_t sink_fault_count = 0;
  // Control-plane frames the service could not interpret as a known request:
  // malformed JSON, a frame with no `type`, or an unknown request type (docs/20
  // §诊断指标 `ignored_message_count`, server half). Field-level semantic rejects of
  // an otherwise-well-formed request are NOT counted here — those are handled
  // requests, not ignored messages.
  std::uint64_t ignored_message_count = 0;
  std::string active_segment_id;
  std::uint64_t active_revision = 0;
  std::uint64_t active_attempt_id = 0;
  std::uint64_t queued_segment_count = 0;
  std::string engine_name;
};

// Per-segment bookkeeping the revision window needs (docs/20 §段队列与 revision,
// ADR-020 决策 3, DEC-P5-003). Guarded by `mutex_`.
struct SegmentRecord {
  std::uint64_t revision = 0;
  std::uint64_t attempt_id = 0;
  std::string text;      // latest accepted full snapshot
  bool is_final = false;
  bool audio_emitted = false;  // any chunk already committed for this segment
  bool done = false;           // segment_done already emitted (final=true)
  bool in_flight = false;      // the worker is inside ch8_say_utf8 for it
  bool queued = false;         // sits in queue_ and has not started yet
};

// TTS session core (P5-V2). The control (main) thread owns open/attach_ring/
// speak/end/drain_events; one synthesis worker pulls the segment queue in FIFO
// arrival order and is the only ring writer (docs/20 §单 worker 串行). A newer
// revision of a segment may replace it only while it has committed no `audio`;
// replacing an in-flight attempt drops the attempt fence so the old call's
// remaining sink callbacks are discarded (zero commits) and the queue continues
// with the new snapshot — a `GENERATING → GENERATING` internal abort, never a
// session cancellation. Data plane stays strict SPSC: only this service writes
// slots and write_pos, only the TS client advances read_pos, and a full ring
// pauses the worker instead of overwriting unread slots.
class TtsSession {
 public:
  explicit TtsSession(ITtsEngine* engine);
  ~TtsSession();
  TtsSession(const TtsSession&) = delete;
  TtsSession& operator=(const TtsSession&) = delete;

  OpenResult open(const OpenParams& params, std::string& error);
  bool attach_ring(diis::audio::SharedRing&& ring, std::size_t capacity, std::uint64_t generation,
                   std::string& error);
  // Validates the snapshot and enqueues (or replaces) it. The worker wakes only
  // after start_pending_job(), so the caller can send tts.speak_accepted first and
  // every event frame deterministically follows the response.
  SpeakResult speak(const SegmentRequest& request, std::string& error);
  void start_pending_job();
  // Closes the submit window: a later speak() is rejected INVALID_ARGUMENT. The
  // accepted queue keeps draining; once it is empty the worker emits `tts.ended`
  // and closes the event stream (docs/20 §tts.end, issue #58).
  EndResult end(std::string& error);
  // Session-level termination (docs/20 §取消与 -15 区分映射, ADR-020 决策 4): set the
  // bridge cancel flag (an in-flight Sink then returns non-zero and the upstream
  // `-15` is classified as a normal cancel), drop the attempt fence, clear the
  // segment queue and discard every undispatched event. GENERATING moves to the
  // frozen CANCELLED terminal; any other state takes the session-close branch
  // without inventing a Generation-graph edge. Idempotent, never throws.
  void cancel();
  std::vector<SessionEvent> drain_events();
  int event_fd() const { return event_fd_; }
  SessionState state() const;
  // True once `tts.ended` has been dispatched (docs/20 §tts.end). `tts.end_ack`
  // uses it to report `ended` instead of `draining` when `end()` drained a session
  // that was already empty and emitted the terminator synchronously.
  bool ended_emitted() const;
  // Counts a control-plane frame the service could not turn into a known request
  // (malformed JSON, a frame with no `type`, or an unknown request type) —
  // docs/20 §诊断指标 `ignored_message_count`, server half.
  void record_ignored_message() { ignored_message_count_.fetch_add(1, std::memory_order_relaxed); }
  SessionStats stats() const;
  const OpenParams& params() const { return params_; }
  void close();

 private:
  // 960 output samples per chunk at the negotiated rate (60/40/20 ms at
  // 16/24/48 kHz, all 10 ms multiples); payload 1920 B stays far below
  // kMaxPayloadBytes (docs/20 §分块粒度与序号).
  static constexpr std::size_t kChunkSamples = 960;

  // docs/05 frozen TTS Generation windows (docs/20 §错误、超时与恢复).
  static constexpr std::uint64_t kFirstChunkTimeoutMs = 3000;
  static constexpr std::uint64_t kInterChunkTimeoutMs = 2000;

  static int sink_trampoline(void* user, const std::int16_t* pcm, std::size_t samples);
  bool on_pcm(const std::int16_t* pcm, std::size_t samples);
  void run_queue();
  void run_segment(SegmentRequest request);
  // One resettable deadline covers both frozen windows (docs/05 首包 3 s / 块间 2 s;
  // docs/20 §错误、超时与恢复 "统一定义无分支", issue #59): armed when the worker
  // enters `synthesize` (3 s first-chunk window), pushed out to now+2 s on every
  // Sink callback arrival, and cancelled the moment `synthesize` returns — so the
  // wait between the last block and the call returning is covered by the very same
  // watchdog, with no second timer and no "or" branch anywhere.
  void start_watchdog();
  void run_watchdog();
  // Arm/reset/cancel all run under `mutex_`. The only "fire" side effect is the
  // attempt-fence drop (`active_attempt_id_ = 0`) — the identical engine-side
  // abort the V3 cancel path uses — plus the single TIMEOUT terminal event, so no
  // later block commits and no `segment_done`/second error can follow.
  void arm_watchdog_locked();
  void reset_watchdog_locked();
  void cancel_watchdog_locked();
  void fire_timeout_locked();
  bool wait_ring_space();
  bool publish_chunk(std::size_t samples);
  // `tts.ended` once the submit window is closed and nothing is queued or running
  // (docs/20 §tts.end). Callers hold `mutex_`; a terminal error/cancel suppresses it.
  void emit_ended_locked();
  void flush_tail();
  // Chunks everything the engine produced, then the resampler's stream-edge
  // tail (issue #61 owns the tail math; #57 owns when a stream ends).
  void finish_stream();
  void emit_error(const SegmentRequest& request, int rc);
  void wake_event_fd();

  // Session-level termination: close() sets stop_ now, and `tts.cancel` will set
  // session_cancelled_ when issue #58 turns the session CANCELLED (docs/20
  // §取消与 -15 区分). The two stay separate so a cancel can abort synthesis and
  // stop dispatching without joining the worker through the teardown path.
  bool terminating() const { return stop_.load() || session_cancelled_.load(); }
  // Attempt fence for the worker's current call (docs/20 §单 worker 串行).
  bool attempt_live() const {
    return running_attempt_id_ == active_attempt_id_.load(std::memory_order_acquire);
  }
  // The two stream-owning terminals (CANCELLED/FAILED). A recorded terminal is never
  // rewritten by end/cancel/close and always suppresses a later `tts.ended`
  // (docs/05 终态唯一). Callers hold `mutex_`, so this reads `state_` lock-free.
  bool is_terminal_locked() const {
    return state_ == SessionState::CANCELLED || state_ == SessionState::FAILED;
  }
  // Discard queued segments and clear every `queued` flag. cancel/close/emit_error/
  // fire_timeout all drop the queue on a terminal; keeping it in one place means a
  // new terminal path cannot forget the `queued` reset (docs/20 §tts.cancel).
  void drop_queue_locked();

  enum class DiagKind { EngineReturn, FirstChunkTimeout, InterChunkTimeout };
  // Single source for the sanitized engine diagnostic shared by the stderr line and
  // the terminal event's `error_message`, so stderr and the wire message can never
  // drift apart (docs/20 §错误、超时与恢复 — 原始负码只写脱敏诊断与 message, issue #59).
  // `rc_or_limit` is the upstream code for EngineReturn or the window ms otherwise;
  // `last_error` only applies to the engine-return path. Segment text never appears.
  std::string format_engine_diagnostic(DiagKind kind, int rc_or_limit,
                                       const char* last_error) const;

  ITtsEngine* engine_;
  int event_fd_ = -1;
  std::atomic<bool> stop_{false};
  std::atomic<bool> session_cancelled_{false};

  OpenParams params_{};
  bool opened_ = false;

  mutable std::mutex mutex_;
  std::condition_variable job_cv_;
  // Watchdog thread state, all guarded by `mutex_`; `watchdog_cv_` carries the
  // deadline arm/reset/cancel wakeups and the expiry check itself.
  std::thread watchdog_thread_;
  std::condition_variable watchdog_cv_;
  bool watchdog_armed_ = false;
  bool watchdog_first_window_ = true;
  std::uint64_t watchdog_deadline_ns_ = 0;
  // Set right before the engine call and cleared as the first instruction after it
  // returns: "synthesize 正常返回立即取消看门狗" (docs/20 §错误、超时与恢复) without
  // waiting on the session mutex. Only consulted to stand the watchdog down.
  std::atomic<bool> synth_in_flight_{false};
  std::deque<SessionEvent> events_;
  std::deque<std::string> queue_;
  std::unordered_map<std::string, SegmentRecord> segments_;
  std::uint64_t last_attempt_id_ = 0;
  bool submit_window_closed_ = false;
  // The worker is inside `run_segment` (i.e. inside `ch8_say_utf8`). Guarded by
  // `mutex_`; the `tts.ended` terminator must not fire while an attempt runs.
  bool attempt_running_ = false;
  bool ended_emitted_ = false;
  SessionState state_ = SessionState::IDLE;
  std::thread worker_;

  // Worker-thread-owned publish state (single writer thread).
  diis::audio::SharedRing ring_;
  std::size_t capacity_ = 0;
  std::uint64_t ring_generation_ = 0;
  bool ring_attached_ = false;
  std::deque<std::int16_t> pending_;
  // Engine-exit resampler: bit-exact pass-through at 16k, deterministic
  // windowed-sinc polyphase at 24k/48k (issue #61; see resampler.h).
  OutputResampler resampler_;
  std::uint64_t running_attempt_id_ = 0;
  std::string active_segment_id_;
  std::uint64_t active_revision_ = 0;
  std::uint64_t chunk_index_ = 0;
  std::uint64_t sample_cursor_ = 0;
  std::atomic<std::uint64_t> active_attempt_id_{0};

  std::atomic<std::uint64_t> speak_accepted_count_{0};
  std::atomic<std::uint64_t> audio_chunk_count_{0};
  std::atomic<std::uint64_t> bytes_published_{0};
  std::atomic<std::uint64_t> segment_done_count_{0};
  std::atomic<std::uint64_t> error_count_{0};
  std::atomic<std::uint64_t> first_chunk_timeout_count_{0};
  std::atomic<std::uint64_t> inter_chunk_timeout_count_{0};
  std::atomic<std::uint64_t> ring_backpressure_count_{0};
  std::atomic<std::uint64_t> revision_replaced_count_{0};
  std::atomic<std::uint64_t> synthesis_abort_attempt_count_{0};
  std::atomic<std::uint64_t> stale_or_discarded_chunk_count_{0};
  std::atomic<std::uint64_t> end_count_{0};
  std::atomic<std::uint64_t> cancel_count_{0};
  std::atomic<std::uint64_t> sink_fault_count_{0};
  std::atomic<std::uint64_t> ignored_message_count_{0};
};

// Maps an upstream negative code to the frozen error vocabulary
// (docs/20 §上游返回码映射表). retryable/message are filled by the caller.
struct EngineError {
  const char* code;
  bool retryable;
};

EngineError map_engine_error(int rc);

// Upstream ships exactly three voices; ids outside this whitelist are refused at
// `tts.open` (docs/20 §参数校验边界, DEC-P5-001).
bool voice_supported(const std::string& voice_id);

}  // namespace diis::tts
