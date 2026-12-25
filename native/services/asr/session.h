#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine.h"
#include "frame_ring.h"
#include "resampler.h"
#include "shared_ring.h"

namespace diis::asr {

enum class SessionState { IDLE, PRIMED, CLAIMED, FINALIZING, CLOSED };

enum class PushResult { Accepted, Ignored, StaleEpoch, StaleGeneration, Invalid };

enum class PrimeResult { Primed, Ignored, Invalid };

struct RingConfig {
  std::string source_id;
  std::uint64_t generation = 0;
  int initial_sample_rate = 48000;
  int initial_channels = 2;
};

struct FramePush {
  std::uint64_t sequence = 0;
  std::uint64_t start_sample = 0;
  std::uint64_t end_sample = 0;
  std::uint64_t monotonic_timestamp_ns = 0;
  std::uint64_t generation = 0;
  std::uint64_t epoch = 0;
  bool has_epoch = false;
  bool discontinuity = false;
  bool backpressure = false;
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
  bool discontinuity = false;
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
  std::uint64_t rejected_stale_epochs = 0;
  std::uint64_t ring_overflows = 0;
  std::uint64_t backpressure_count = 0;
  std::uint64_t discontinuity_count = 0;
  std::uint64_t engine_restarts = 0;
  int resample_ratio = 0;
  std::uint64_t ignored_events = 0;
};

// docs/05 ASR Session. P4-V2 adds the 2 s pre-roll window, claim ownership,
// release/reset/close idempotence, epoch/generation isolation, backpressure and
// discontinuity propagation. finalize timeout and crash recovery belong to V3.
class AsrSession {
 public:
  static constexpr std::size_t kPreRollFrames = 200;
  static constexpr std::uint64_t kPreRollSamples = 32000;  // 2 s at 16 kHz

  explicit AsrSession(IAsrEngine* engine);
  ~AsrSession();

  AsrSession(const AsrSession&) = delete;
  AsrSession& operator=(const AsrSession&) = delete;

  bool open(const std::string& session_id, std::uint64_t epoch, std::string* error);
  bool attach_ring(diis::audio::SharedRing ring, const RingConfig& config, std::string* error);

  // Arm the pre-roll window. `ingest_frames` frames already written to the
  // data-plane ring are drained into the window; later pushes extend it.
  PrimeResult prime(std::size_t ingest_frames, std::string* error,
                    std::optional<std::uint64_t> expected_start = std::nullopt,
                    std::optional<std::uint64_t> expected_end = std::nullopt);
  bool claim(const std::string& utterance_id, std::string* error);
  PushResult push(const FramePush& frame);
  // Returns Final when the engine produced one; Pending when FINALIZING awaits
  // the timeout path (P4-V3).
  enum class FinalizeResult { Final, Pending, Rejected };
  FinalizeResult finalize(const std::string& utterance_id);
  void abort_finalize();
  bool release(const std::string& utterance_id);
  void reset();
  void close();

  SessionState state() const { return state_; }
  std::size_t primed_frames() const { return pre_roll_.size(); }
  std::vector<SessionEvent> drain_events();
  const SessionStats& stats() const { return stats_; }

 private:
  struct PrimedFrame {
    std::vector<std::int16_t> pcm;
    std::uint64_t start_sample = 0;
    std::uint64_t end_sample = 0;
    std::uint64_t generation = 0;
    std::string source_id;
  };

  enum class FrameResult { Ok, NoFrame, MetadataMismatch, StaleGeneration, InvalidFormat };

  FrameResult pop_ring_frame(diis::audio::FrameHeader& header, std::vector<std::int16_t>& pcm16,
                             const FramePush* meta, std::string* error);
  void ingest_pre_roll(std::vector<std::int16_t> pcm, const diis::audio::FrameHeader& header);
  void trim_pre_roll();
  void replay_pre_roll();
  void clear_pre_roll();
  void discard_ring_frame();
  void drain_ring();
  void emit_hypotheses(const std::vector<Hypothesis>& hypotheses);
  SessionEvent make_event(SessionEvent::Kind kind);

  IAsrEngine* engine_;
  SessionState state_ = SessionState::IDLE;
  std::string session_id_;
  std::string utterance_id_;
  // Last utterance that already emitted a final; makes a late finalize() from
  // the losing side of the endpoint/finalize race idempotent (ADR-019 rule 5).
  std::string finalized_utterance_id_;
  std::uint64_t epoch_ = 0;
  std::uint32_t revision_ = 0;

  diis::audio::SharedRing ring_;
  bool has_ring_ = false;
  std::unique_ptr<diis::audio::FrameRing> frames_;
  RingConfig ring_config_{};

  MonoResampler resampler_;
  std::vector<std::uint8_t> payload_;

  std::deque<PrimedFrame> pre_roll_;
  std::uint64_t pre_roll_samples_ = 0;
  bool pending_discontinuity_ = false;

  bool has_last_frame_ = false;
  std::uint64_t last_sequence_ = 0;
  std::uint64_t last_generation_ = 0;
  std::uint64_t last_dropped_ = 0;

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
