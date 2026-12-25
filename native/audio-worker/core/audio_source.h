#pragma once

#include <cstdint>

#include "audio_frame.h"

namespace diis::audio {

// AudioSource states (docs/05): CLOSED -> OPENING -> CAPTURING;
// CAPTURING -> RECOVERING on device loss; RECOVERING -> CAPTURING on
// reappearance (immediate) or -> FAILED after the backoff budget.
enum class SourceState { Closed, Opening, Capturing, Recovering, Failed };

struct ReconnectPolicy {
  std::uint32_t max_attempts = 10;
  std::uint64_t base_backoff_ns = 200'000'000;   // 200 ms
  std::uint64_t max_backoff_ns = 2'000'000'000;  // 2 s
};

// Owns the generation counter and the reconnect state machine. Generation
// increments on every successful (re)open; frames from older generations are
// rejected (ADR-008, TEST-AUD-005).
class AudioSource {
 public:
  explicit AudioSource(ReconnectPolicy policy = {});

  bool open(std::uint64_t now_ns);
  bool opened(std::uint64_t now_ns);
  bool device_lost(std::uint64_t now_ns);
  bool node_reappeared(std::uint64_t now_ns);
  bool tick(std::uint64_t now_ns);
  bool fail();

  bool accept(const FrameHeader& header) const;

  SourceState state() const { return state_; }
  std::uint64_t generation() const { return generation_; }
  std::uint64_t lost_at_ns() const { return lost_at_ns_; }
  std::uint64_t recovery_ns() const { return recovery_ns_; }
  std::uint32_t attempts() const { return attempts_; }
  std::uint64_t next_attempt_ns() const { return next_attempt_ns_; }

 private:
  std::uint64_t backoff_ns(std::uint32_t attempt) const;

  ReconnectPolicy policy_;
  SourceState state_ = SourceState::Closed;
  std::uint64_t generation_ = 0;
  std::uint64_t lost_at_ns_ = 0;
  std::uint64_t recovery_ns_ = 0;
  std::uint32_t attempts_ = 0;
  std::uint64_t next_attempt_ns_ = 0;
};

}  // namespace diis::audio
