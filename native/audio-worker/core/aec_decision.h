#pragma once

#include <cstdint>
#include <string>

#include "aec_observation.h"

namespace diis::audio {

// Frozen nine-value BargeInReason (schemas/diis-v0.3.schema.ts:181-183).
enum class BargeInReason {
  Ok,
  NotPlaying,
  AecUnavailable,
  AecNotConverged,
  ReferenceGap,
  NearEndUnknown,
  NoNearEnd,
  ReverseGenerationMismatch,
  TooShort,
};

// Frozen wire spelling (schema:181-183).
const char* to_string(BargeInReason reason);

// Frozen decideBargeIn context (schema:185-186).
struct BargeInContext {
  bool playing = false;
  std::int64_t reference_generation = 0;
  std::int64_t min_duration_ms = 0;
};

// Empty string when the context is in the frozen domain (reference_generation
// and min_duration_ms non-negative); otherwise a stable reason.
std::string validateBargeInContext(const BargeInContext& ctx);

struct BargeInDecision {
  bool interrupt = false;
  BargeInReason reason = BargeInReason::NotPlaying;
};

// Pure, engine-agnostic Protected Barge-in gate — C++ mirror of the frozen
// TurnDecisionProvider.decideBargeIn (schemas/diis-v0.3.schema.ts:184-187).
// Fail-closed decision order is docs/22 §门控与状态机's nine-row table, which is
// identical to src/core/barge-in.ts:
//   NOT_PLAYING > AEC_UNAVAILABLE > AEC_NOT_CONVERGED > REFERENCE_GAP >
//   REVERSE_GENERATION_MISMATCH > NEAR_END_UNKNOWN > NO_NEAR_END > TOO_SHORT > OK.
// Only OK interrupts, and only when health == CONVERGED, reference_gap is false,
// reverse_generation == ctx.reference_generation, near_end == NEAR_END,
// near_end_duration_ms >= min_duration_ms and playing is true.
BargeInDecision decideBargeIn(const AecObservation& obs, const BargeInContext& ctx);

}  // namespace diis::audio
