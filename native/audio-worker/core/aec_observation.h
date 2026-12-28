#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace diis::audio {

// C++ mirror of the frozen AEC vocabulary (schemas/diis-v0.3.schema.ts:57-58).
enum class AecHealth { Unavailable, Adapting, Converged, Degraded };
enum class NearEnd { NearEnd, EchoOnly, Silence, Unknown };

// Frozen wire spellings (schema:57-58); used for JSON metadata and diagnostics.
const char* to_string(AecHealth health);
const char* to_string(NearEnd near_end);

// C++ mirror of the frozen AecObservation (schema:59-66). The numeric fields are
// signed so out-of-domain inputs can be represented and rejected by validation
// rather than silently wrapping (TS `number` is unconstrained too).
struct AecObservation {
  AecHealth health = AecHealth::Unavailable;
  NearEnd near_end = NearEnd::Unknown;
  bool reference_gap = false;
  /** 本次证据所依据的播放参考代次 (schema:64). */
  std::int64_t reverse_generation = 0;
  /** 连续 NEAR_END 时长，单位 ms (schema:65). */
  std::int64_t near_end_duration_ms = 0;
};

// Empty string when the observation is in the frozen field domain
// (reverse_generation >= 0 and near_end_duration_ms >= 0); otherwise a stable
// reason. Callers validate at their boundary before handing evidence to the gate
// (docs/22 §门控与状态机; CODING_STANDARDS §8).
std::string validateAecObservation(const AecObservation& obs);

// Validated construction: returns std::nullopt (and fills *error when non-null)
// for out-of-domain inputs instead of producing an invalid observation.
std::optional<AecObservation> makeAecObservation(AecHealth health, NearEnd near_end,
                                                 bool reference_gap,
                                                 std::int64_t reverse_generation,
                                                 std::int64_t near_end_duration_ms,
                                                 std::string* error = nullptr);

}  // namespace diis::audio
