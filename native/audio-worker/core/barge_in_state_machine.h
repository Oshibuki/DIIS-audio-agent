#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "aec_observation.h"

namespace diis::audio {

// docs/05 §Barge-in states (frozen vocabulary).
enum class BargeInState { Disarmed, Armed, Candidate, Stopping, Silent };

const char* to_string(BargeInState state);

// One accepted state transition (docs/05 edges only).
struct BargeInTransition {
  BargeInState from = BargeInState::Disarmed;
  BargeInState to = BargeInState::Disarmed;
  std::string event;  // docs/05 edge label
  std::uint64_t at_ns = 0;
};

// docs/05 §Barge-in state machine (P6-V7, issue #76).
//
// Legal edges (docs/05:99-105):
//   DISARMED -> ARMED:     playback_started & aec_converged
//   ARMED    -> CANDIDATE: near_end
//   CANDIDATE-> ARMED:     evidence_lost
//   CANDIDATE-> STOPPING:  gate_ok
//   STOPPING -> SILENT:    physical_silence
//   ARMED    -> DISARMED:  aec_not_converged
//   SILENT   -> DISARMED:  playback_started
// Explicit stop acceptance goes straight to SILENT from any non-SILENT state
// (docs/05 显式非法转换 row: "stop accepted 直接视为 SILENT").
// An automatic DISARMED->STOPPING (or ARMED->STOPPING) is rejected and counted.
//
// Timeout rules (docs/05): CANDIDATE 1 s, STOPPING 2 s — `tick()` records one
// warning per state visit.
class BargeInStateMachine {
 public:
  static constexpr std::uint64_t kDefaultCandidateTimeoutNs = 1'000'000'000ULL;
  static constexpr std::uint64_t kDefaultStoppingTimeoutNs = 2'000'000'000ULL;

  BargeInStateMachine();
  BargeInStateMachine(std::uint64_t candidate_timeout_ns,
                      std::uint64_t stopping_timeout_ns);

  BargeInState state() const { return state_; }
  bool playing() const { return playing_; }
  bool active() const {
    return state_ != BargeInState::Disarmed && state_ != BargeInState::Silent;
  }

  // New playback session started: SILENT -> DISARMED. From DISARMED it only
  // sets the session flag that lets a converged AEC arm the machine.
  bool onPlaybackStarted(std::uint64_t now_ns);

  // AEC / reference precondition update:
  //  - DISARMED -> ARMED when playing && health==CONVERGED && reference_ready
  //    && !reference_gap;
  //  - ARMED -> DISARMED when health != CONVERGED (aec_not_converged);
  //  - CANDIDATE -> ARMED (evidence_lost) then ARMED -> DISARMED on health !=
  //    CONVERGED;
  //  - STOPPING / SILENT are untouched (a stop in flight is never cancelled).
  bool onAecState(AecHealth health, bool reference_ready, bool reference_gap,
                  std::uint64_t now_ns);

  // ARMED -> CANDIDATE (`near_end`). Stays CANDIDATE when already there.
  bool onNearEnd(std::uint64_t now_ns);
  // CANDIDATE -> ARMED (`evidence_lost`).
  bool onEvidenceLost(std::uint64_t now_ns);
  // CANDIDATE -> STOPPING (`gate_ok`). Rejected from DISARMED/ARMED/SILENT; a
  // duplicate while STOPPING is ignored without counting a rejected attempt.
  bool onGateOk(std::uint64_t now_ns);
  // STOPPING -> SILENT (`physical_silence`).
  bool onPhysicalSilence(std::uint64_t now_ns);
  // Explicit stop accepted: any non-SILENT state -> SILENT (`stop_accepted`);
  // idempotent when already SILENT.
  bool onStopAccepted(std::uint64_t now_ns);

  // Timeout watchdog: returns true when a new timeout warning was recorded.
  bool tick(std::uint64_t now_ns);

  std::uint64_t rejected_attempts() const { return rejected_attempts_; }
  std::uint64_t timeout_warnings() const { return timeout_warnings_; }
  bool timeout_warned_in_state() const { return timeout_warned_; }

  const std::vector<BargeInTransition>& transitions() const { return transitions_; }
  std::vector<BargeInTransition> drainTransitions();
  std::uint64_t transition_count() const { return transitions_.size(); }
  std::uint64_t state_entered_ns() const { return state_entered_ns_; }

 private:
  static bool legalEdge(BargeInState from, BargeInState to);
  bool transitionTo(BargeInState to, const char* event, std::uint64_t now_ns);
  bool recordTransition(BargeInState to, const char* event, std::uint64_t now_ns);

  BargeInState state_ = BargeInState::Disarmed;
  bool playing_ = false;
  std::uint64_t candidate_timeout_ns_ = kDefaultCandidateTimeoutNs;
  std::uint64_t stopping_timeout_ns_ = kDefaultStoppingTimeoutNs;
  std::uint64_t state_entered_ns_ = 0;
  bool timeout_warned_ = false;
  std::uint64_t rejected_attempts_ = 0;
  std::uint64_t timeout_warnings_ = 0;
  std::vector<BargeInTransition> transitions_;
};

}  // namespace diis::audio
