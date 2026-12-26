// Issue #70 (P6-V1) CI unit tests — engine-agnostic Protected Barge-in gate:
// the frozen TurnDecisionProvider.decideBargeIn semantics (schemas/diis-v0.3.schema.ts
// :181-187), the frozen AecObservation validation domain and the FakeAECProvider
// adapter. Covers TEST-BRG-004 (reference gap), TEST-BRG-005 (AEC unavailable /
// near-end unknown) and TEST-BRG-006 (reverse generation mismatch), plus the full
// nine-reason BargeInReason table. No hardware, no PipeWire, no real AEC engine.
#include <cstdint>
#include <string>
#include <vector>

#include "aec_decision.h"
#include "aec_observation.h"
#include "aec_provider.h"
#include "fake_aec_provider.h"
#include "test_framework.h"

using namespace diis::audio;

namespace {

AecObservation good_observation() {
  return AecObservation{AecHealth::Converged, NearEnd::NearEnd, false, 7, 150};
}

BargeInContext good_context() {
  BargeInContext ctx;
  ctx.playing = true;
  ctx.reference_generation = 7;
  ctx.min_duration_ms = 150;
  return ctx;
}

AecAudioFrame make_frame(std::uint64_t generation, std::uint8_t marker) {
  AecAudioFrame frame;
  frame.header.generation = generation;
  frame.header.sequence = generation + 1;
  frame.header.start_sample = 0;
  frame.header.end_sample = 480;
  frame.header.monotonic_timestamp_ns = 1000 + generation;
  frame.header.sample_rate = 48000;
  frame.header.channels = 2;
  frame.header.format = AudioFormat::S16LE;
  frame.header.payload_bytes = 4;
  frame.payload = {marker, 0, marker, 0};
  return frame;
}

}  // namespace

// TEST-BRG-004 (E3, CI) · reference_gap=true suppresses automatic barge-in even
// when every other observation field says NEAR_END at full duration.
TEST(test_brg_004_reference_gap_rejects_barge_in) {
  AecObservation obs = good_observation();
  obs.reference_gap = true;
  const BargeInDecision decision = decideBargeIn(obs, good_context());
  CHECK(!decision.interrupt);
  CHECK(decision.reason == BargeInReason::ReferenceGap);

  // Same evidence through the Fake AEC adapter (pushReference/process path).
  FakeAecProvider provider;
  provider.injectObservation(obs);
  const AecProcessResult processed = provider.process(make_frame(7, 0x11));
  const BargeInDecision via_provider = decideBargeIn(processed.observation, good_context());
  CHECK(!via_provider.interrupt);
  CHECK(via_provider.reason == BargeInReason::ReferenceGap);
}

// TEST-BRG-005 (E3, CI) · AEC UNAVAILABLE and near-end UNKNOWN are never
// sufficient evidence: both refuse automatic barge-in with their own reason.
TEST(test_brg_005_unavailable_and_unknown_near_end_reject) {
  AecObservation unavailable = good_observation();
  unavailable.health = AecHealth::Unavailable;
  const BargeInDecision no_aec = decideBargeIn(unavailable, good_context());
  CHECK(!no_aec.interrupt);
  CHECK(no_aec.reason == BargeInReason::AecUnavailable);

  AecObservation unknown = good_observation();
  unknown.near_end = NearEnd::Unknown;
  const BargeInDecision no_near_end = decideBargeIn(unknown, good_context());
  CHECK(!no_near_end.interrupt);
  CHECK(no_near_end.reason == BargeInReason::NearEndUnknown);

  FakeAecProvider provider;
  provider.injectObservation(unknown);
  const AecProcessResult processed = provider.process(make_frame(7, 0x22));
  const BargeInDecision via_provider = decideBargeIn(processed.observation, good_context());
  CHECK(!via_provider.interrupt);
  CHECK(via_provider.reason == BargeInReason::NearEndUnknown);
}

// TEST-BRG-006 (E3, CI) · evidence produced before an AEC reset carries the old
// reverse_generation; after reset bumped the generation, the gate refuses it.
TEST(test_brg_006_reverse_generation_mismatch_after_reset) {
  FakeAecProvider provider;
  AecObservation evidence = good_observation();
  evidence.reverse_generation = provider.reverse_generation();  // 0 before reset
  provider.injectObservation(evidence);
  const AecProcessResult stale = provider.process(make_frame(7, 0x33));

  provider.reset("device_change");  // reverse_generation -> 1
  CHECK_EQ(provider.reverse_generation(), std::int64_t{1});
  BargeInContext ctx = good_context();
  ctx.reference_generation = provider.reverse_generation();

  const BargeInDecision decision = decideBargeIn(stale.observation, ctx);
  CHECK(!decision.interrupt);
  CHECK(decision.reason == BargeInReason::ReverseGenerationMismatch);

  // Direct mismatch (handler return current generation, evidence older).
  AecObservation old = good_observation();
  old.reverse_generation = 6;
  const BargeInDecision direct = decideBargeIn(old, good_context());
  CHECK(!direct.interrupt);
  CHECK(direct.reason == BargeInReason::ReverseGenerationMismatch);
}

// The frozen nine-value BargeInReason vocabulary, verbatim (schema:181-183).
TEST(barge_in_reason_names_match_frozen_vocabulary) {
  CHECK_EQ(std::string(to_string(BargeInReason::Ok)), std::string("OK"));
  CHECK_EQ(std::string(to_string(BargeInReason::NotPlaying)), std::string("NOT_PLAYING"));
  CHECK_EQ(std::string(to_string(BargeInReason::AecUnavailable)), std::string("AEC_UNAVAILABLE"));
  CHECK_EQ(std::string(to_string(BargeInReason::AecNotConverged)),
           std::string("AEC_NOT_CONVERGED"));
  CHECK_EQ(std::string(to_string(BargeInReason::ReferenceGap)), std::string("REFERENCE_GAP"));
  CHECK_EQ(std::string(to_string(BargeInReason::NearEndUnknown)), std::string("NEAR_END_UNKNOWN"));
  CHECK_EQ(std::string(to_string(BargeInReason::NoNearEnd)), std::string("NO_NEAR_END"));
  CHECK_EQ(std::string(to_string(BargeInReason::ReverseGenerationMismatch)),
           std::string("REVERSE_GENERATION_MISMATCH"));
  CHECK_EQ(std::string(to_string(BargeInReason::TooShort)), std::string("TOO_SHORT"));

  CHECK_EQ(std::string(to_string(AecHealth::Unavailable)), std::string("UNAVAILABLE"));
  CHECK_EQ(std::string(to_string(AecHealth::Adapting)), std::string("ADAPTING"));
  CHECK_EQ(std::string(to_string(AecHealth::Converged)), std::string("CONVERGED"));
  CHECK_EQ(std::string(to_string(AecHealth::Degraded)), std::string("DEGRADED"));

  CHECK_EQ(std::string(to_string(NearEnd::NearEnd)), std::string("NEAR_END"));
  CHECK_EQ(std::string(to_string(NearEnd::EchoOnly)), std::string("ECHO_ONLY"));
  CHECK_EQ(std::string(to_string(NearEnd::Silence)), std::string("SILENCE"));
  CHECK_EQ(std::string(to_string(NearEnd::Unknown)), std::string("UNKNOWN"));
}

// Full nine-reason table: every reason is reachable, only OK interrupts, and the
// interrupt=true/false flag always agrees with the reason.
TEST(barge_in_gate_table_drives_all_nine_reasons) {
  struct Row {
    AecObservation obs;
    BargeInContext ctx;
    BargeInReason expected;
    bool interrupt;
  };
  std::vector<Row> rows;

  {  // NOT_PLAYING
    Row row{good_observation(), good_context(), BargeInReason::NotPlaying, false};
    row.ctx.playing = false;
    rows.push_back(row);
  }
  {  // AEC_UNAVAILABLE
    Row row{good_observation(), good_context(), BargeInReason::AecUnavailable, false};
    row.obs.health = AecHealth::Unavailable;
    rows.push_back(row);
  }
  {  // AEC_NOT_CONVERGED (ADAPTING)
    Row row{good_observation(), good_context(), BargeInReason::AecNotConverged, false};
    row.obs.health = AecHealth::Adapting;
    rows.push_back(row);
  }
  {  // AEC_NOT_CONVERGED (DEGRADED)
    Row row{good_observation(), good_context(), BargeInReason::AecNotConverged, false};
    row.obs.health = AecHealth::Degraded;
    rows.push_back(row);
  }
  {  // REFERENCE_GAP
    Row row{good_observation(), good_context(), BargeInReason::ReferenceGap, false};
    row.obs.reference_gap = true;
    rows.push_back(row);
  }
  {  // REVERSE_GENERATION_MISMATCH
    Row row{good_observation(), good_context(), BargeInReason::ReverseGenerationMismatch, false};
    row.obs.reverse_generation = 6;
    rows.push_back(row);
  }
  {  // NEAR_END_UNKNOWN
    Row row{good_observation(), good_context(), BargeInReason::NearEndUnknown, false};
    row.obs.near_end = NearEnd::Unknown;
    rows.push_back(row);
  }
  {  // NO_NEAR_END (ECHO_ONLY)
    Row row{good_observation(), good_context(), BargeInReason::NoNearEnd, false};
    row.obs.near_end = NearEnd::EchoOnly;
    rows.push_back(row);
  }
  {  // NO_NEAR_END (SILENCE)
    Row row{good_observation(), good_context(), BargeInReason::NoNearEnd, false};
    row.obs.near_end = NearEnd::Silence;
    rows.push_back(row);
  }
  {  // TOO_SHORT
    Row row{good_observation(), good_context(), BargeInReason::TooShort, false};
    row.obs.near_end_duration_ms = 149;
    rows.push_back(row);
  }
  {  // OK
    rows.push_back({good_observation(), good_context(), BargeInReason::Ok, true});
  }

  for (const auto& row : rows) {
    const BargeInDecision decision = decideBargeIn(row.obs, row.ctx);
    CHECK(decision.reason == row.expected);
    CHECK_EQ(decision.interrupt, row.interrupt);
    CHECK_EQ(decision.interrupt, row.expected == BargeInReason::Ok);
  }

  const BargeInReason all_reasons[] = {
      BargeInReason::Ok,
      BargeInReason::NotPlaying,
      BargeInReason::AecUnavailable,
      BargeInReason::AecNotConverged,
      BargeInReason::ReferenceGap,
      BargeInReason::NearEndUnknown,
      BargeInReason::NoNearEnd,
      BargeInReason::ReverseGenerationMismatch,
      BargeInReason::TooShort,
  };
  for (const BargeInReason reason : all_reasons) {
    bool covered = false;
    for (const auto& row : rows) covered = covered || row.expected == reason;
    CHECK(covered);
  }
}

// docs/22 §门控与状态机 table order == src/core/barge-in.ts fail-closed order:
// when several conditions fail at once, the first reason in the table wins.
TEST(gate_picks_the_first_failing_reason_in_table_order) {
  AecObservation obs = good_observation();
  obs.health = AecHealth::Unavailable;
  obs.reference_gap = true;
  obs.reverse_generation = 1;
  obs.near_end = NearEnd::Unknown;
  obs.near_end_duration_ms = 0;
  BargeInContext ctx = good_context();
  ctx.playing = false;
  CHECK(decideBargeIn(obs, ctx).reason == BargeInReason::NotPlaying);

  ctx.playing = true;
  CHECK(decideBargeIn(obs, ctx).reason == BargeInReason::AecUnavailable);

  obs.health = AecHealth::Adapting;
  CHECK(decideBargeIn(obs, ctx).reason == BargeInReason::AecNotConverged);

  obs.health = AecHealth::Converged;
  CHECK(decideBargeIn(obs, ctx).reason == BargeInReason::ReferenceGap);

  obs.reference_gap = false;
  CHECK(decideBargeIn(obs, ctx).reason == BargeInReason::ReverseGenerationMismatch);

  obs.reverse_generation = ctx.reference_generation;
  CHECK(decideBargeIn(obs, ctx).reason == BargeInReason::NearEndUnknown);

  obs.near_end = NearEnd::Silence;
  CHECK(decideBargeIn(obs, ctx).reason == BargeInReason::NoNearEnd);

  obs.near_end = NearEnd::NearEnd;
  CHECK(decideBargeIn(obs, ctx).reason == BargeInReason::TooShort);

  obs.near_end_duration_ms = ctx.min_duration_ms;
  const BargeInDecision ok = decideBargeIn(obs, ctx);
  CHECK(ok.interrupt);
  CHECK(ok.reason == BargeInReason::Ok);
}

// Boundary: near_end_duration_ms == min_duration_ms is enough; one millisecond
// less is TOO_SHORT; a zero threshold accepts a zero duration.
TEST(gate_min_duration_boundary_is_inclusive) {
  AecObservation obs = good_observation();
  obs.near_end_duration_ms = 150;
  BargeInContext ctx = good_context();
  ctx.min_duration_ms = 150;
  CHECK(decideBargeIn(obs, ctx).reason == BargeInReason::Ok);

  ctx.min_duration_ms = 151;
  CHECK(decideBargeIn(obs, ctx).reason == BargeInReason::TooShort);

  obs.near_end_duration_ms = 0;
  ctx.min_duration_ms = 0;
  CHECK(decideBargeIn(obs, ctx).reason == BargeInReason::Ok);
}

// AecObservation construction validation mirrors the frozen TS field domain:
// reverse_generation and near_end_duration_ms must be non-negative.
TEST(observation_construction_validates_frozen_domain) {
  std::string error;
  const auto valid = makeAecObservation(AecHealth::Converged, NearEnd::NearEnd, true, 7, 0,
                                        &error);
  CHECK(valid.has_value());
  CHECK(error.empty());
  CHECK(valid->health == AecHealth::Converged);
  CHECK(valid->near_end == NearEnd::NearEnd);
  CHECK(valid->reference_gap);
  CHECK_EQ(valid->reverse_generation, std::int64_t{7});
  CHECK_EQ(valid->near_end_duration_ms, std::int64_t{0});
  CHECK(validateAecObservation(*valid).empty());

  error.clear();
  const auto negative_duration =
      makeAecObservation(AecHealth::Converged, NearEnd::NearEnd, false, 7, -1, &error);
  CHECK(!negative_duration.has_value());
  CHECK(!error.empty());
  AecObservation bad_duration = good_observation();
  bad_duration.near_end_duration_ms = -1;
  CHECK(!validateAecObservation(bad_duration).empty());

  error.clear();
  const auto negative_generation =
      makeAecObservation(AecHealth::Converged, NearEnd::NearEnd, false, -1, 0, &error);
  CHECK(!negative_generation.has_value());
  CHECK(!error.empty());
  AecObservation bad_generation = good_observation();
  bad_generation.reverse_generation = -1;
  CHECK(!validateAecObservation(bad_generation).empty());

  // A default observation is in-domain (fail-closed health/near_end) and the
  // gate rejects it as AEC_UNAVAILABLE.
  const AecObservation fresh;
  CHECK(validateAecObservation(fresh).empty());
  CHECK(decideBargeIn(fresh, good_context()).reason == BargeInReason::AecUnavailable);
}

// Frozen AECProvider contract (pushReference/process/reset + readonly id) through
// the FakeAecProvider adapter, including injectable observation and programmable
// reset behaviour.
TEST(fake_aec_provider_implements_frozen_contract) {
  FakeAecProvider provider;
  CHECK(!provider.id().empty());
  CHECK_EQ(provider.id(), std::string("fake-aec"));
  CHECK_EQ(provider.reference_frames(), std::uint64_t{0});
  CHECK_EQ(provider.processed_frames(), std::uint64_t{0});
  CHECK_EQ(provider.reset_count(), std::uint64_t{0});
  CHECK_EQ(provider.reverse_generation(), std::int64_t{0});

  const AecAudioFrame reference = make_frame(4, 0x44);
  provider.pushReference(reference);
  provider.pushReference(reference);
  CHECK_EQ(provider.reference_frames(), std::uint64_t{2});
  CHECK_EQ(provider.last_reference_generation(), std::uint64_t{4});
  CHECK_EQ(provider.processed_frames(), std::uint64_t{0});

  // No DSP in the fake: capture passes through unchanged; default observation
  // is fail-closed and stamped with the current reverse_generation.
  const AecAudioFrame capture = make_frame(7, 0x55);
  const AecProcessResult default_result = provider.process(capture);
  CHECK_EQ(provider.processed_frames(), std::uint64_t{1});
  CHECK_EQ(default_result.cleaned.header.generation, capture.header.generation);
  CHECK_EQ(default_result.cleaned.payload, capture.payload);
  CHECK(default_result.observation.health == AecHealth::Unavailable);
  CHECK(default_result.observation.near_end == NearEnd::Unknown);
  CHECK(!default_result.observation.reference_gap);
  CHECK_EQ(default_result.observation.reverse_generation, std::int64_t{0});
  CHECK_EQ(default_result.observation.near_end_duration_ms, std::int64_t{0});

  // Injected observation is returned verbatim.
  AecObservation injected = good_observation();
  injected.reverse_generation = 5;
  provider.injectObservation(injected);
  const AecProcessResult injected_result = provider.process(capture);
  CHECK(injected_result.observation.health == AecHealth::Converged);
  CHECK(injected_result.observation.near_end == NearEnd::NearEnd);
  CHECK_EQ(injected_result.observation.reverse_generation, std::int64_t{5});
  CHECK_EQ(injected_result.observation.near_end_duration_ms, std::int64_t{150});

  // Built-in reset bookkeeping.
  provider.reset("reference_gap");
  CHECK_EQ(provider.reset_count(), std::uint64_t{1});
  CHECK_EQ(provider.reverse_generation(), std::int64_t{1});
  CHECK_EQ(provider.last_reset_reason(), std::string("reference_gap"));
  CHECK_EQ(provider.processed_frames(), std::uint64_t{2});
  CHECK_EQ(provider.reference_frames(), std::uint64_t{2});

  // Programmable reset behaviour runs after the built-in bookkeeping and can
  // change what the next process() emits.
  std::string observed_reason;
  provider.setResetHandler([&](const std::string& reason) {
    observed_reason = reason;
    provider.clearInjectedObservation();
  });
  provider.reset("drift");
  CHECK_EQ(observed_reason, std::string("drift"));
  CHECK_EQ(provider.reset_count(), std::uint64_t{2});
  CHECK_EQ(provider.reverse_generation(), std::int64_t{2});
  const AecProcessResult after_reset = provider.process(capture);
  CHECK(after_reset.observation.health == AecHealth::Unavailable);
  CHECK_EQ(after_reset.observation.reverse_generation, std::int64_t{2});
}

int main() { return diis::test::run_all(); }
