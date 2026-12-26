#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "engine.h"
#include "resampler.h"
#include "shared_ring.h"

namespace diis::tts {

// docs/05 TTS Generation states plus session CLOSED. P5-V1 drives
// IDLE→GENERATING→COMPLETE/FAILED; CANCELLED and the queue edges land with the
// cancel/queue slices (issue #56 §本切片不含).
enum class SessionState { IDLE, GENERATING, COMPLETE, CANCELLED, FAILED, CLOSED };

enum class OpenResult { Ok, Invalid, Unsupported };

enum class SpeakResult { Accepted, Invalid, Unsupported };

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
};

struct SessionEvent {
  enum class Kind { AudioReady, SegmentDone, Error };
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
  std::uint64_t ring_backpressure_count = 0;
};

// TTS session core for the P5-V1 single-segment tracer bullet. The control
// (main) thread owns open/attach_ring/speak/drain_events; one synthesis worker
// owns the engine call and the ring publish (docs/20 §会话层状态机映射: 单
// worker 串行). Data plane is strict SPSC: only this service writes slots and
// write_pos, only the TS client advances read_pos; a full ring pauses the
// worker (ring_backpressure_count) and never overwrites unread slots.
class TtsSession {
 public:
  explicit TtsSession(ITtsEngine* engine);
  ~TtsSession();
  TtsSession(const TtsSession&) = delete;
  TtsSession& operator=(const TtsSession&) = delete;

  OpenResult open(const OpenParams& params, std::string& error);
  bool attach_ring(diis::audio::SharedRing&& ring, std::size_t capacity, std::uint64_t generation,
                   std::string& error);
  // Validates and stores the job; the worker starts only after
  // start_pending_job(), so the caller can send tts.speak_accepted first and
  // every event frame follows the response deterministically.
  SpeakResult speak(const SegmentRequest& request, std::string& error);
  void start_pending_job();
  std::vector<SessionEvent> drain_events();
  int event_fd() const { return event_fd_; }
  SessionState state() const;
  SessionStats stats() const;
  const OpenParams& params() const { return params_; }
  void close();

 private:
  // 960 output samples per chunk at the negotiated rate (60/40/20 ms at
  // 16/24/48 kHz, all 10 ms multiples); payload 1920 B stays far below
  // kMaxPayloadBytes (docs/20 §分块粒度与序号).
  static constexpr std::size_t kChunkSamples = 960;

  static int sink_trampoline(void* user, const std::int16_t* pcm, std::size_t samples);
  bool on_pcm(const std::int16_t* pcm, std::size_t samples);
  void run_segment(SegmentRequest request);
  bool wait_ring_space();
  bool publish_chunk(std::size_t samples);
  void flush_tail();
  void emit(SessionEvent event);

  ITtsEngine* engine_;
  int event_fd_ = -1;
  std::atomic<bool> stop_{false};

  OpenParams params_{};
  bool opened_ = false;

  mutable std::mutex mutex_;
  std::condition_variable job_cv_;
  std::deque<SessionEvent> events_;
  bool has_job_ = false;
  SegmentRequest job_;
  SessionState state_ = SessionState::IDLE;
  bool segment_started_ = false;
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
  std::string active_segment_id_;
  std::uint64_t active_revision_ = 0;
  std::uint64_t chunk_index_ = 0;
  std::uint64_t sample_cursor_ = 0;

  std::atomic<std::uint64_t> speak_accepted_count_{0};
  std::atomic<std::uint64_t> audio_chunk_count_{0};
  std::atomic<std::uint64_t> bytes_published_{0};
  std::atomic<std::uint64_t> segment_done_count_{0};
  std::atomic<std::uint64_t> error_count_{0};
  std::atomic<std::uint64_t> ring_backpressure_count_{0};
};

// Maps an upstream negative code to the frozen error vocabulary
// (docs/20 §上游返回码映射表). retryable/message are filled by the caller.
struct EngineError {
  const char* code;
  bool retryable;
};

EngineError map_engine_error(int rc);

}  // namespace diis::tts
