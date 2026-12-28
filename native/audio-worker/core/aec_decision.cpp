#include "aec_decision.h"

namespace diis::audio {

const char* to_string(BargeInReason reason) {
  switch (reason) {
    case BargeInReason::Ok: return "OK";
    case BargeInReason::NotPlaying: return "NOT_PLAYING";
    case BargeInReason::AecUnavailable: return "AEC_UNAVAILABLE";
    case BargeInReason::AecNotConverged: return "AEC_NOT_CONVERGED";
    case BargeInReason::ReferenceGap: return "REFERENCE_GAP";
    case BargeInReason::NearEndUnknown: return "NEAR_END_UNKNOWN";
    case BargeInReason::NoNearEnd: return "NO_NEAR_END";
    case BargeInReason::ReverseGenerationMismatch: return "REVERSE_GENERATION_MISMATCH";
    case BargeInReason::TooShort: return "TOO_SHORT";
  }
  return "NOT_PLAYING";
}

std::string validateBargeInContext(const BargeInContext& ctx) {
  if (ctx.reference_generation < 0) return "reference_generation must be >= 0";
  if (ctx.min_duration_ms < 0) return "min_duration_ms must be >= 0";
  return {};
}

BargeInDecision decideBargeIn(const AecObservation& obs, const BargeInContext& ctx) {
  auto no = [](BargeInReason reason) { return BargeInDecision{false, reason}; };
  if (!ctx.playing) return no(BargeInReason::NotPlaying);
  if (obs.health == AecHealth::Unavailable) return no(BargeInReason::AecUnavailable);
  if (obs.health != AecHealth::Converged) return no(BargeInReason::AecNotConverged);
  if (obs.reference_gap) return no(BargeInReason::ReferenceGap);
  if (obs.reverse_generation != ctx.reference_generation) {
    return no(BargeInReason::ReverseGenerationMismatch);
  }
  if (obs.near_end == NearEnd::Unknown) return no(BargeInReason::NearEndUnknown);
  if (obs.near_end != NearEnd::NearEnd) return no(BargeInReason::NoNearEnd);
  if (obs.near_end_duration_ms < ctx.min_duration_ms) return no(BargeInReason::TooShort);
  return BargeInDecision{true, BargeInReason::Ok};
}

}  // namespace diis::audio
