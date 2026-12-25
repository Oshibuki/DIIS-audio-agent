#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "engine.h"
#include "frame_ring.h"
#include "resampler.h"
#include "shared_ring.h"

namespace diis::asr {

enum class SessionState { IDLE, PRIMED, CLAIMED, FINALIZING, CLOSED };

enum class PushResult { Accepted, Backpressure, Rejected, Ignored };

struct RingConfig {
  std::string source_id;
  std::uint64_t generation = 0;
  int sample_rate = 48000;
  int channels = 2;
};

struct FramePush {
  std::uint64_t sequence = 0;
  std::uint64_t start_sample = 0;
  std::uint64_t end_sample = 0;
  std::uint64_t monotonic_timestamp_ns = 0;
  std::uint64_t generation = 0;
  bool discontinuity = false;
  std::uint32_t byte_length = 0;
};

struct SessionEvent {
  enum class Kind { Partial, Final, Error };
  Kind kind = Kind::Partial;
  std::string utterance_id;
  std::uint32_t revision = 0;
  std::string text;
  std::string source_id;
  std::uint64_t generation = 0;
  std::uint64_t start_sample = 0;
  std::uint64_t end_sample = 0;
  std::uint64_t epoch = 0;
  std::string error_code;
  std::string error_message;
  bool retryable = false;
};

struct SessionStats {
  std::uint64_t partial_count = 0;
  std::uint64_t final_count = 0;
  std::uint64_t error_count = 0;
  std::uint64_t finalize_timeout_count = 0;
  std::uint64_t rejected_stale_frames = 0;
  std::uint64_t backpressure_count = 0;
  std::uint64_t ring_overflows = 0;
  std::uint64_t engine_restarts = 0;
  int resample_ratio = 0;
  std::uint64_t ignored_events = 0;
};

// docs/05 ASR Session, minimal P4-V1 subset: open/claim/push/finalize/close.
// prime has no pre-roll yet, release/reset only perform the documented state
// transition; their P4-V2 semantics are out of this slice.
class AsrSession {
 public:
  explicit AsrSession(IAsrEngine* engine);
  ~AsrSession();

  AsrSession(const AsrSession&) = delete;
  AsrSession& operator=(const AsrSession&) = delete;

  bool open(const std::string& session_id, std::uint64_t epoch, std::string* error);
  bool attach_ring(diis::audio::SharedRing ring, const RingConfig& config, std::string* error);

  void prime();
  bool claim(const std::string& utterance_id, std::string* error);
  PushResult push(const FramePush& frame);
  // Returns Final when the engine produced one; Pending when FINALIZING awaits
  // the timeout path (P4-V3).
  enum class FinalizeResult { Final, Pending, Rejected };
  FinalizeResult finalize(const std::string& utterance_id);
  void abort_finalize();
  void release();
  void reset();
  void close();

  SessionState state() const { return state_; }
  std::vector<SessionEvent> drain_events();
  const SessionStats& stats() const { return stats_; }

 private:
  void emit_hypotheses(const std::vector<Hypothesis>& hypotheses);
  SessionEvent make_event(SessionEvent::Kind kind) const;

  IAsrEngine* engine_;
  SessionState state_ = SessionState::IDLE;
  std::string session_id_;
  std::string utterance_id_;
  std::uint64_t epoch_ = 0;
  std::uint32_t revision_ = 0;

  diis::audio::SharedRing ring_;
  bool has_ring_ = false;
  std::unique_ptr<diis::audio::FrameRing> frames_;
  RingConfig ring_config_{};

  MonoResampler resampler_;
  std::vector<std::uint8_t> payload_;

  bool has_range_ = false;
  std::uint64_t generation_pin_ = 0;
  std::string range_source_id_;
  std::uint64_t range_generation_ = 0;
  std::uint64_t range_start_ = 0;
  std::uint64_t range_end_ = 0;

  std::vector<SessionEvent> events_;
  SessionStats stats_{};
};

}  // namespace diis::asr
