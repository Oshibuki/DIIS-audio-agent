#include "barge_in_state_machine.h"

namespace diis::audio {

const char* to_string(BargeInState state) {
  switch (state) {
    case BargeInState::Disarmed: return "DISARMED";
    case BargeInState::Armed: return "ARMED";
    case BargeInState::Candidate: return "CANDIDATE";
    case BargeInState::Stopping: return "STOPPING";
    case BargeInState::Silent: return "SILENT";
  }
  return "DISARMED";
}

BargeInStateMachine::BargeInStateMachine() = default;

BargeInStateMachine::BargeInStateMachine(std::uint64_t candidate_timeout_ns,
                                         std::uint64_t stopping_timeout_ns)
    : candidate_timeout_ns_(candidate_timeout_ns),
      stopping_timeout_ns_(stopping_timeout_ns) {}

bool BargeInStateMachine::legalEdge(BargeInState from, BargeInState to) {
  switch (from) {
    case BargeInState::Disarmed:
      return to == BargeInState::Armed;
    case BargeInState::Armed:
      return to == BargeInState::Candidate || to == BargeInState::Disarmed;
    case BargeInState::Candidate:
      return to == BargeInState::Armed || to == BargeInState::Stopping;
    case BargeInState::Stopping:
      return to == BargeInState::Silent;
    case BargeInState::Silent:
      return to == BargeInState::Disarmed;
  }
  return false;
}

bool BargeInStateMachine::recordTransition(BargeInState to, const char* event,
                                           std::uint64_t now_ns) {
  transitions_.push_back(BargeInTransition{state_, to, event, now_ns});
  state_ = to;
  state_entered_ns_ = now_ns;
  timeout_warned_ = false;
  return true;
}

bool BargeInStateMachine::transitionTo(BargeInState to, const char* event,
                                       std::uint64_t now_ns) {
  if (!legalEdge(state_, to)) return false;
  return recordTransition(to, event, now_ns);
}

bool BargeInStateMachine::onPlaybackStarted(std::uint64_t now_ns) {
  playing_ = true;
  if (state_ == BargeInState::Silent) {
    return transitionTo(BargeInState::Disarmed, "playback_started", now_ns);
  }
  return false;
}

bool BargeInStateMachine::onAecState(AecHealth health, bool reference_ready,
                                     bool reference_gap, std::uint64_t now_ns) {
  if (state_ == BargeInState::Stopping || state_ == BargeInState::Silent) {
    return false;
  }
  bool changed = false;
  if (health != AecHealth::Converged) {
    if (state_ == BargeInState::Candidate) {
      changed |= transitionTo(BargeInState::Armed, "evidence_lost", now_ns);
    }
    if (state_ == BargeInState::Armed) {
      changed |= transitionTo(BargeInState::Disarmed, "aec_not_converged", now_ns);
    }
    return changed;
  }
  if (state_ == BargeInState::Disarmed && playing_ && reference_ready &&
      !reference_gap) {
    changed |= transitionTo(BargeInState::Armed, "playback_started&aec_converged",
                            now_ns);
  }
  return changed;
}

bool BargeInStateMachine::onNearEnd(std::uint64_t now_ns) {
  if (state_ != BargeInState::Armed) return false;
  return transitionTo(BargeInState::Candidate, "near_end", now_ns);
}

bool BargeInStateMachine::onEvidenceLost(std::uint64_t now_ns) {
  if (state_ != BargeInState::Candidate) return false;
  return transitionTo(BargeInState::Armed, "evidence_lost", now_ns);
}

bool BargeInStateMachine::onGateOk(std::uint64_t now_ns) {
  if (state_ == BargeInState::Candidate) {
    return transitionTo(BargeInState::Stopping, "gate_ok", now_ns);
  }
  if (state_ != BargeInState::Stopping) ++rejected_attempts_;
  return false;
}

bool BargeInStateMachine::onPhysicalSilence(std::uint64_t now_ns) {
  if (state_ != BargeInState::Stopping) return false;
  return transitionTo(BargeInState::Silent, "physical_silence", now_ns);
}

bool BargeInStateMachine::onStopAccepted(std::uint64_t now_ns) {
  playing_ = false;
  if (state_ == BargeInState::Silent) return false;
  return recordTransition(BargeInState::Silent, "stop_accepted", now_ns);
}

bool BargeInStateMachine::tick(std::uint64_t now_ns) {
  if (timeout_warned_) return false;
  const std::uint64_t timeout_ns = state_ == BargeInState::Candidate
                                       ? candidate_timeout_ns_
                                       : (state_ == BargeInState::Stopping
                                              ? stopping_timeout_ns_
                                              : 0);
  if (timeout_ns == 0) return false;
  if (now_ns < state_entered_ns_) return false;
  if (now_ns - state_entered_ns_ < timeout_ns) return false;
  timeout_warned_ = true;
  ++timeout_warnings_;
  return true;
}

std::vector<BargeInTransition> BargeInStateMachine::drainTransitions() {
  std::vector<BargeInTransition> out;
  out.swap(transitions_);
  return out;
}

}  // namespace diis::audio
