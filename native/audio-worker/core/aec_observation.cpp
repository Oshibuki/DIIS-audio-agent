#include "aec_observation.h"

#include <utility>

namespace diis::audio {

const char* to_string(AecHealth health) {
  switch (health) {
    case AecHealth::Unavailable: return "UNAVAILABLE";
    case AecHealth::Adapting: return "ADAPTING";
    case AecHealth::Converged: return "CONVERGED";
    case AecHealth::Degraded: return "DEGRADED";
  }
  return "UNAVAILABLE";
}

const char* to_string(NearEnd near_end) {
  switch (near_end) {
    case NearEnd::NearEnd: return "NEAR_END";
    case NearEnd::EchoOnly: return "ECHO_ONLY";
    case NearEnd::Silence: return "SILENCE";
    case NearEnd::Unknown: return "UNKNOWN";
  }
  return "UNKNOWN";
}

std::string validateAecObservation(const AecObservation& obs) {
  if (obs.reverse_generation < 0) return "reverse_generation must be >= 0";
  if (obs.near_end_duration_ms < 0) return "near_end_duration_ms must be >= 0";
  return {};
}

std::optional<AecObservation> makeAecObservation(AecHealth health, NearEnd near_end,
                                                 bool reference_gap,
                                                 std::int64_t reverse_generation,
                                                 std::int64_t near_end_duration_ms,
                                                 std::string* error) {
  AecObservation obs;
  obs.health = health;
  obs.near_end = near_end;
  obs.reference_gap = reference_gap;
  obs.reverse_generation = reverse_generation;
  obs.near_end_duration_ms = near_end_duration_ms;
  std::string reason = validateAecObservation(obs);
  if (!reason.empty()) {
    if (error != nullptr) *error = std::move(reason);
    return std::nullopt;
  }
  if (error != nullptr) error->clear();
  return obs;
}

}  // namespace diis::audio
