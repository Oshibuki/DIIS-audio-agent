// Issue #76 (P6-V7) CI unit + E3 tests — capture-side near-end detection,
// docs/05 Barge-in state machine, AecObservation five-field production and
// end-to-end Fake AEC barge-in (converged + sustained near-end -> auto
// interrupt; AEC unavailable / reference gap -> no auto interrupt; explicit
// stop always effective; state transitions observable). No hardware, no
// PipeWire, no WebRTC/APM dependency.
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "aec_decision.h"
#include "aec_near_end.h"
#include "aec_observation.h"
#include "aec_provider.h"
#include "aec_reference_tap.h"
#include "barge_in_engine.h"
#include "barge_in_state_machine.h"
#include "constants.h"
#include "fake_aec_provider.h"
#include "frame_ring.h"
#include "playback_control.h"
#include "playback_controller.h"
#include "playback_drain_gate.h"
#include "playback_driver.h"
#include "test_framework.h"

using namespace diis::audio;
using namespace std::chrono_literals;

namespace {

constexpr std::uint64_t kMs = 1'000'000ULL;
constexpr std::int16_t kLoudSample = 8000;   // 0.244 RMS -> about -12.3 dBFS
constexpr std::int16_t kSilentSample = 0;    // -120 dBFS floor
constexpr std::int16_t kMidSample = 164;     // 0.005 RMS -> about -46.0 dBFS

void fill_pcm(AecAudioFrame& frame, std::int16_t sample) {
  frame.payload.resize(kFramePayloadBytes);
  const std::uint16_t bits = static_cast<std::uint16_t>(sample);
  const std::uint8_t lo = static_cast<std::uint8_t>(bits & 0xff);
  const std::uint8_t hi = static_cast<std::uint8_t>((bits >> 8) & 0xff);
  for (std::size_t i = 0; i < kFramePayloadBytes; i += 2) {
    frame.payload[i] = lo;
    frame.payload[i + 1] = hi;
  }
}

AecAudioFrame make_capture(std::uint64_t capture_generation, std::uint64_t ts_ns,
                           std::int16_t sample) {
  AecAudioFrame frame;
  frame.header.generation = capture_generation;
  frame.header.monotonic_timestamp_ns = ts_ns;
  frame.header.sample_rate = static_cast<std::uint32_t>(kSampleRate);
  frame.header.channels = static_cast<std::uint16_t>(kChannels);
  frame.header.format = AudioFormat::S16LE;
  frame.header.payload_bytes = static_cast<std::uint32_t>(kFramePayloadBytes);
  fill_pcm(frame, sample);
  return frame;
}

AecObservation obs(AecHealth health, NearEnd near_end,
                   std::int64_t reverse_generation = 1) {
  return AecObservation{health, near_end, false, reverse_generation, 0};
}

struct EngineHarness {
  std::vector<std::uint8_t> region;
  FrameRing ring;
  PlaybackController controller;
  std::atomic<std::uint64_t> generation{1};
  BackpressureSubmitter submitter;
  PlaybackSinkCore core;
  AecReferenceTap tap;
  FakeAecProvider provider;
  BargeInEngine engine;
  PlaybackControl control;
  PlaybackDrainGate gate;

  explicit EngineHarness(BargeInEngineConfig config = {},
                         std::uint64_t start_generation = 1)
      : region(FrameRing::required_bytes(kPlaybackRingFrames)),
        ring(region.data(), kPlaybackRingFrames),
        controller(ring),
        generation(start_generation),
        submitter(controller, ring, generation),
        core(ring, generation),
        tap(generation, AecReferenceTapConfig{.enabled = true}),
        engine(provider, tap, config),
        control("tx-e2e", "s1", 0),
        gate(controller, core) {
    FrameRing::init_region(region.data(), kPlaybackRingFrames);
    tap.attach(core);
  }
};

// Submit + write out one 10 ms playback frame through the real P5 driver and
// the V2 reference tee (write-out instant = mark_written).
bool submit_and_write(EngineHarness& h, std::uint8_t tag, std::uint64_t written_ns) {
  std::array<std::uint8_t, kFramePayloadBytes> pcm{};
  for (std::size_t i = 0; i < pcm.size(); ++i) {
    pcm[i] = static_cast<std::uint8_t>((tag * 31u + i) & 0xffu);
  }
  if (h.submitter.submit_frame(pcm.data(), pcm.size(), 5ms) != SubmitResult::Submitted) {
    return false;
  }
  PlaybackSinkCore::ConsumedFrame frame{};
  if (h.core.next_output_frame(frame) != PlaybackSinkCore::Outcome::Emitted) return false;
  h.core.mark_written(frame, written_ns);
  return true;
}

BargeInFrameResult run_cycle(EngineHarness& h, std::uint64_t now_ns, std::uint8_t tag,
                             bool write_ref, std::int16_t capture_sample) {
  if (write_ref) CHECK(submit_and_write(h, tag, now_ns));
  AecAudioFrame capture = make_capture(1, now_ns, capture_sample);
  return h.engine.processCapture(capture, now_ns);
}

std::uint8_t tag_for(int i) { return static_cast<std::uint8_t>((i % 250) + 1); }

}  // namespace

TEST(near_end_energy_detector_hysteresis_and_rms) {
  // Independent known-good literals: full-scale alternating ~0 dBFS, half-scale
  // DC is 20*log10(0.5) = -6.02 dBFS, silence sits at the -120 dBFS floor.
  AecAudioFrame alternation;
  alternation.payload.resize(kFramePayloadBytes);
  for (std::size_t i = 0; i < kFrameSamples * kChannels; ++i) {
    const std::int16_t v = (i % 2 == 0) ? 32767 : -32767;
    const std::uint16_t bits = static_cast<std::uint16_t>(v);
    alternation.payload[i * 2] = static_cast<std::uint8_t>(bits & 0xff);
    alternation.payload[i * 2 + 1] = static_cast<std::uint8_t>((bits >> 8) & 0xff);
  }
  const double full_db = pcm_rms_dbfs(alternation.payload.data(), alternation.payload.size());
  CHECK(full_db > -0.1 && full_db < 0.1);

  AecAudioFrame half;
  fill_pcm(half, 16384);
  const double half_db = pcm_rms_dbfs(half.payload.data(), half.payload.size());
  CHECK(std::fabs(half_db - (-6.02)) < 0.05);

  AecAudioFrame silence;
  fill_pcm(silence, 0);
  const double silence_db = pcm_rms_dbfs(silence.payload.data(), silence.payload.size());
  CHECK(std::fabs(silence_db - (-120.0)) < 0.05);
  CHECK(std::fabs(pcm_rms_dbfs(nullptr, 0) - (-120.0)) < 0.05);

  NearEndConfig config;  // defaults -40 dBFS enter / -50 dBFS exit
  EnergyNearEndDetector detector(config);
  CHECK(!detector.active());

  AecAudioFrame loud;
  fill_pcm(loud, 655);  // 655/32768 = 0.01999 -> -33.98 dBFS >= -40
  CHECK(detector.update(loud));
  CHECK(detector.active());
  CHECK(detector.last_rms_dbfs() > -40.0);

  // Between the thresholds (-46 dBFS): hysteresis holds the active state.
  AecAudioFrame mid;
  fill_pcm(mid, kMidSample);
  CHECK(detector.update(mid));
  CHECK(detector.active());

  AecAudioFrame quiet;
  fill_pcm(quiet, 16);  // about -66.2 dBFS <= -50 -> exit
  CHECK(!detector.update(quiet));
  CHECK(!detector.active());

  // Mid again from inactive: below the enter threshold -> stays inactive.
  CHECK(!detector.update(mid));
  CHECK(!detector.active());
  CHECK_EQ(detector.frames(), std::uint64_t{4});
}

TEST(near_end_dual_source_fusion_is_conservative) {
  // Agreement preserves the engine/provider verdict.
  CHECK(fuseNearEnd(NearEnd::NearEnd, true) == NearEnd::NearEnd);
  CHECK(fuseNearEnd(NearEnd::EchoOnly, false) == NearEnd::EchoOnly);
  CHECK(fuseNearEnd(NearEnd::Silence, false) == NearEnd::Silence);
  // Disagreement is never promoted to NEAR_END.
  CHECK(fuseNearEnd(NearEnd::NearEnd, false) == NearEnd::Unknown);
  CHECK(fuseNearEnd(NearEnd::EchoOnly, true) == NearEnd::Unknown);
  CHECK(fuseNearEnd(NearEnd::Silence, true) == NearEnd::Unknown);
  // UNKNOWN is never promoted, regardless of energy.
  CHECK(fuseNearEnd(NearEnd::Unknown, true) == NearEnd::Unknown);
  CHECK(fuseNearEnd(NearEnd::Unknown, false) == NearEnd::Unknown);

  // Route B single-source energy helper: inside the estimation window -> UNKNOWN.
  CHECK(energyOnlyNearEnd(true, true, false) == NearEnd::Unknown);
  CHECK(energyOnlyNearEnd(false, false, false) == NearEnd::Unknown);
  CHECK(energyOnlyNearEnd(true, false, true) == NearEnd::NearEnd);
  CHECK(energyOnlyNearEnd(false, true, true) == NearEnd::EchoOnly);
  CHECK(energyOnlyNearEnd(false, false, true) == NearEnd::Silence);
}

TEST(state_machine_docs05_edges_and_illegal_auto_stop_guard) {
  BargeInStateMachine sm;
  CHECK(sm.state() == BargeInState::Disarmed);

  // DISARMED -> STOPPING (automatic) is illegal (docs/05): rejected, no transition.
  CHECK(!sm.onGateOk(100));
  CHECK(sm.state() == BargeInState::Disarmed);
  CHECK_EQ(sm.rejected_attempts(), std::uint64_t{1});
  CHECK_EQ(sm.transition_count(), std::uint64_t{0});

  // Arming needs playback_started & aec_converged (plus reference ready, no gap).
  sm.onPlaybackStarted(1000);
  CHECK(sm.state() == BargeInState::Disarmed);
  CHECK(!sm.onAecState(AecHealth::Converged, /*reference_ready=*/false, false, 1010));
  CHECK(sm.state() == BargeInState::Disarmed);
  CHECK(!sm.onAecState(AecHealth::Converged, true, /*reference_gap=*/true, 1020));
  CHECK(sm.state() == BargeInState::Disarmed);
  CHECK(sm.onAecState(AecHealth::Converged, true, false, 1030));
  CHECK(sm.state() == BargeInState::Armed);

  // ARMED -> CANDIDATE -> ARMED (evidence lost) -> CANDIDATE -> STOPPING.
  CHECK(sm.onNearEnd(1040));
  CHECK(sm.state() == BargeInState::Candidate);
  CHECK(sm.onEvidenceLost(1050));
  CHECK(sm.state() == BargeInState::Armed);
  CHECK(sm.onNearEnd(1060));
  CHECK(sm.onGateOk(1070));
  CHECK(sm.state() == BargeInState::Stopping);
  CHECK(!sm.onGateOk(1080));  // already stopping: no duplicate transition
  CHECK(sm.onPhysicalSilence(1090));
  CHECK(sm.state() == BargeInState::Silent);

  // SILENT -> DISARMED on a new playback start, then DISARMED -> ARMED.
  CHECK(sm.onPlaybackStarted(2000));
  CHECK(sm.state() == BargeInState::Disarmed);
  CHECK(sm.onAecState(AecHealth::Converged, true, false, 2010));
  CHECK(sm.state() == BargeInState::Armed);
  // CANDIDATE cannot be jumped over: gate_ok from ARMED is rejected too.
  CHECK(!sm.onGateOk(2015));
  CHECK(sm.state() == BargeInState::Armed);
  CHECK_EQ(sm.rejected_attempts(), std::uint64_t{2});
  // ARMED -> DISARMED: aec_not_converged.
  CHECK(sm.onAecState(AecHealth::Degraded, true, false, 2020));
  CHECK(sm.state() == BargeInState::Disarmed);

  // Explicit stop accepted bypasses straight to SILENT from any state.
  CHECK(sm.onStopAccepted(3000));
  CHECK(sm.state() == BargeInState::Silent);
  CHECK(!sm.onStopAccepted(3010));
  CHECK(sm.state() == BargeInState::Silent);

  const auto& tr = sm.transitions();
  CHECK_EQ(tr.size(), std::uint64_t{10});
  CHECK(tr[0].from == BargeInState::Disarmed && tr[0].to == BargeInState::Armed &&
        tr[0].event == "playback_started&aec_converged" && tr[0].at_ns == 1030);
  CHECK(tr[1].from == BargeInState::Armed && tr[1].to == BargeInState::Candidate &&
        tr[1].event == "near_end");
  CHECK(tr[2].from == BargeInState::Candidate && tr[2].to == BargeInState::Armed &&
        tr[2].event == "evidence_lost");
  CHECK(tr[3].from == BargeInState::Armed && tr[3].to == BargeInState::Candidate);
  CHECK(tr[4].from == BargeInState::Candidate && tr[4].to == BargeInState::Stopping &&
        tr[4].event == "gate_ok");
  CHECK(tr[5].from == BargeInState::Stopping && tr[5].to == BargeInState::Silent &&
        tr[5].event == "physical_silence");
  CHECK(tr[6].from == BargeInState::Silent && tr[6].to == BargeInState::Disarmed &&
        tr[6].event == "playback_started");
  CHECK(tr[7].from == BargeInState::Disarmed && tr[7].to == BargeInState::Armed);
  CHECK(tr[8].from == BargeInState::Armed && tr[8].to == BargeInState::Disarmed &&
        tr[8].event == "aec_not_converged");
  CHECK(tr[9].from == BargeInState::Disarmed && tr[9].to == BargeInState::Silent &&
        tr[9].event == "stop_accepted");

  // drainTransitions() is the event delivery seam; the second drain is empty.
  CHECK_EQ(sm.drainTransitions().size(), std::uint64_t{10});
  CHECK_EQ(sm.drainTransitions().size(), std::uint64_t{0});
}

TEST(state_machine_candidate_and_stopping_timeouts_warn_once) {
  BargeInStateMachine sm(1'000'000'000ULL, 2'000'000'000ULL);
  sm.onPlaybackStarted(0);
  sm.onAecState(AecHealth::Converged, true, false, 0);
  sm.onNearEnd(0);  // CANDIDATE entered at t=0
  CHECK(!sm.tick(999'999'999ULL));
  CHECK(sm.tick(1'000'000'000ULL));  // 1 s in CANDIDATE
  CHECK_EQ(sm.timeout_warnings(), std::uint64_t{1});
  CHECK(!sm.tick(1'500'000'000ULL));  // once per state visit

  sm.onEvidenceLost(1'500'000'000ULL);
  sm.onNearEnd(1'600'000'000ULL);  // new CANDIDATE visit at 1.6 s
  CHECK(!sm.tick(2'000'000'000ULL));  // only 400 ms into the new visit
  CHECK(sm.tick(2'600'000'000ULL));
  CHECK_EQ(sm.timeout_warnings(), std::uint64_t{2});

  sm.onGateOk(2'600'000'000ULL);  // STOPPING entered at 2.6 s
  CHECK(!sm.tick(4'599'999'999ULL));
  CHECK(sm.tick(4'600'000'000ULL));  // 2 s in STOPPING
  CHECK_EQ(sm.timeout_warnings(), std::uint64_t{3});
  CHECK(!sm.tick(5'000'000'000ULL));
}

TEST(observation_five_fields_and_energy_fusion_paths) {
  EngineHarness h;
  const std::uint64_t base = 1'000'000'000ULL;
  h.engine.beginPlayback(base);

  // 1) Provider says NEAR_END and capture energy agrees -> NEAR_END, duration
  // accumulates per 10 ms frame; all five fields are produced together.
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd));
  BargeInFrameResult r = run_cycle(h, base, tag_for(0), true, kLoudSample);
  CHECK(r.observation.health == AecHealth::Converged);
  CHECK(r.observation.near_end == NearEnd::NearEnd);
  CHECK(!r.observation.reference_gap);
  CHECK_EQ(r.observation.reverse_generation, std::int64_t{1});
  CHECK_EQ(r.observation.reverse_generation, h.engine.referenceGeneration());
  CHECK_EQ(r.observation.near_end_duration_ms, std::int64_t{10});
  CHECK(validateAecObservation(r.observation).empty());
  CHECK(r.decision.reason == BargeInReason::TooShort);
  CHECK(r.state_after == BargeInState::Candidate);

  // 2) Provider NEAR_END but silent capture energy -> conservative UNKNOWN and
  // the duration resets; candidate evidence is lost back to ARMED.
  r = run_cycle(h, base + 10 * kMs, tag_for(1), true, kSilentSample);
  CHECK(r.observation.near_end == NearEnd::Unknown);
  CHECK_EQ(r.observation.near_end_duration_ms, std::int64_t{0});
  CHECK(r.decision.reason == BargeInReason::NearEndUnknown);
  CHECK(r.state_before == BargeInState::Candidate);
  CHECK(r.state_after == BargeInState::Armed);

  // 3) Provider UNKNOWN is never promoted even with loud capture energy.
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::Unknown));
  r = run_cycle(h, base + 20 * kMs, tag_for(2), true, kLoudSample);
  CHECK(r.observation.near_end == NearEnd::Unknown);
  CHECK(r.decision.reason == BargeInReason::NearEndUnknown);
  CHECK(r.state_after == BargeInState::Armed);

  // 4) Agreed non-speech classes are preserved.
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::EchoOnly));
  r = run_cycle(h, base + 30 * kMs, tag_for(3), true, kSilentSample);
  CHECK(r.observation.near_end == NearEnd::EchoOnly);
  CHECK(r.decision.reason == BargeInReason::NoNearEnd);
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::Silence));
  r = run_cycle(h, base + 40 * kMs, tag_for(4), true, kSilentSample);
  CHECK(r.observation.near_end == NearEnd::Silence);
  CHECK(r.decision.reason == BargeInReason::NoNearEnd);

  // 5) Provider SILENCE vs loud capture energy disagrees -> UNKNOWN.
  r = run_cycle(h, base + 50 * kMs, tag_for(5), true, kLoudSample);
  CHECK(r.observation.near_end == NearEnd::Unknown);

  // 6) Health UNAVAILABLE is produced verbatim and blocks auto interrupt even
  // with NEAR_END evidence.
  h.provider.injectObservation(obs(AecHealth::Unavailable, NearEnd::NearEnd));
  r = run_cycle(h, base + 60 * kMs, tag_for(6), true, kLoudSample);
  CHECK(r.observation.health == AecHealth::Unavailable);
  CHECK(r.observation.near_end == NearEnd::NearEnd);
  CHECK(r.decision.reason == BargeInReason::AecUnavailable);
  CHECK(r.state_after == BargeInState::Disarmed);

  // 7) Health ADAPTING is not converged -> AEC_NOT_CONVERGED.
  h.provider.injectObservation(obs(AecHealth::Adapting, NearEnd::NearEnd));
  r = run_cycle(h, base + 70 * kMs, tag_for(7), true, kLoudSample);
  CHECK(r.observation.health == AecHealth::Adapting);
  CHECK(r.decision.reason == BargeInReason::AecNotConverged);
  CHECK(r.state_after == BargeInState::Disarmed);
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{0});
}

TEST(e2e_fake_aec_converged_sustained_near_end_auto_interrupts) {
  EngineHarness h;
  const std::uint64_t base = 10'000'000'000ULL;
  int stop_action_calls = 0;
  std::uint64_t stop_action_ns = 0;
  h.engine.setStopAction([&](std::uint64_t now_ns) {
    ++stop_action_calls;
    stop_action_ns = now_ns;
    h.control.accept_stop(h.controller, h.core, now_ns, "barge_in_gate");
    h.gate.trigger(now_ns);
  });
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd));
  h.engine.beginPlayback(base);

  // 14 frames = 140 ms sustained NEAR_END: below min_duration_ms (150), stay
  // in CANDIDATE with no stop.
  for (int i = 1; i <= 14; ++i) {
    const std::uint64_t now = base + static_cast<std::uint64_t>(i - 1) * 10 * kMs;
    BargeInFrameResult r = run_cycle(h, now, tag_for(i), true, kLoudSample);
    CHECK(!r.auto_stop_triggered);
    CHECK(r.observation.health == AecHealth::Converged);
    CHECK(r.observation.near_end == NearEnd::NearEnd);
    CHECK(!r.observation.reference_gap);
    CHECK_EQ(r.observation.reverse_generation, std::int64_t{1});
    CHECK_EQ(r.observation.near_end_duration_ms, static_cast<std::int64_t>(i * 10));
    CHECK(validateAecObservation(r.observation).empty());
    CHECK(!r.decision.interrupt);
    CHECK(r.decision.reason == BargeInReason::TooShort);
    CHECK(r.state_after == BargeInState::Candidate);
    CHECK(h.controller.stop_state() == StopState::Running);
  }
  CHECK_EQ(stop_action_calls, 0);
  CHECK_EQ(h.engine.stateMachine().transition_count(), std::uint64_t{2});
  CHECK(h.engine.transitions()[0].from == BargeInState::Disarmed &&
        h.engine.transitions()[0].to == BargeInState::Armed);
  CHECK(h.engine.transitions()[1].from == BargeInState::Armed &&
        h.engine.transitions()[1].to == BargeInState::Candidate);

  // Frame 15 reaches 150 ms: gate OK -> CANDIDATE -> STOPPING, auto stop.
  const std::uint64_t stop_ns = base + 14 * 10 * kMs;
  BargeInFrameResult r15 = run_cycle(h, stop_ns, tag_for(15), true, kLoudSample);
  CHECK(r15.decision.interrupt);
  CHECK(r15.decision.reason == BargeInReason::Ok);
  CHECK(r15.auto_stop_triggered);
  CHECK(r15.state_before == BargeInState::Candidate);
  CHECK(r15.state_after == BargeInState::Stopping);
  CHECK_EQ(r15.observation.near_end_duration_ms, std::int64_t{150});
  CHECK_EQ(stop_action_calls, 1);
  CHECK_EQ(stop_action_ns, stop_ns);
  CHECK(h.controller.stop_state() == StopState::StopAccepted);
  CHECK(h.engine.state() == BargeInState::Stopping);
  const auto snap = h.engine.snapshot();
  CHECK(snap.state == BargeInState::Stopping);
  CHECK_EQ(snap.auto_stops, std::uint64_t{1});
  CHECK_EQ(snap.last_auto_stop_ns, stop_ns);
  CHECK(!snap.playing);
  CHECK_EQ(h.engine.transitions().size(), std::uint64_t{3});
  CHECK(h.engine.transitions()[2].from == BargeInState::Candidate &&
        h.engine.transitions()[2].to == BargeInState::Stopping &&
        h.engine.transitions()[2].event == "gate_ok" &&
        h.engine.transitions()[2].at_ns == stop_ns);

  // StopReceipt and physical silence are separate facts; physical silence
  // drives STOPPING -> SILENT.
  const auto ctl_snap = h.control.snapshot();
  CHECK(ctl_snap.stop_receipt.has_value());
  CHECK_EQ(ctl_snap.stop_receipt->accepted_ns, stop_ns);
  CHECK_EQ(ctl_snap.stop_receipt->submitted_frontier, 15ULL * kFrameSamples);
  const std::uint64_t silence_ns = stop_ns + 5 * kMs;
  std::array<std::uint8_t, 4096> drain_buf{};
  CHECK(h.gate.drain_cycle(drain_buf.data(), drain_buf.size(), silence_ns));
  CHECK(h.gate.drain_complete());
  CHECK(h.engine.onPhysicalSilence(h.gate.drain_complete_ns()));
  CHECK(h.engine.state() == BargeInState::Silent);
  CHECK_EQ(h.engine.snapshot().physical_silences, std::uint64_t{1});
  CHECK_EQ(h.engine.transitions().size(), std::uint64_t{4});
  CHECK(h.engine.transitions()[3].from == BargeInState::Stopping &&
        h.engine.transitions()[3].to == BargeInState::Silent &&
        h.engine.transitions()[3].event == "physical_silence");

  CHECK(h.control.record_physical_silence(silence_ns, "external_loopback", h.gate, h.core,
                                          h.submitter.submitted_frames()));
  const auto ps = h.control.snapshot().physical_silence;
  CHECK(ps.has_value());
  CHECK(ps->ledger_identity_ok);
  CHECK_EQ(ps->observed_ns, silence_ns);
  CHECK(ps->observed_ns != ctl_snap.stop_receipt->accepted_ns);

  // After the stop no further frame can re-trigger the auto stop action.
  const std::uint64_t later_ns = silence_ns + 10 * kMs;
  BargeInFrameResult post = h.engine.processCapture(make_capture(1, later_ns, kLoudSample),
                                                    later_ns);
  CHECK(!post.auto_stop_triggered);
  CHECK(post.decision.reason == BargeInReason::NotPlaying);
  CHECK_EQ(stop_action_calls, 1);
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{1});
  CHECK(h.engine.state() == BargeInState::Silent);
}

TEST(e2e_fake_aec_unavailable_blocks_auto_interrupt_and_explicit_stop_works) {
  EngineHarness h;
  const std::uint64_t base = 20'000'000'000ULL;
  h.provider.injectObservation(obs(AecHealth::Unavailable, NearEnd::NearEnd));
  h.engine.beginPlayback(base);

  for (int i = 1; i <= 25; ++i) {
    const std::uint64_t now = base + static_cast<std::uint64_t>(i - 1) * 10 * kMs;
    BargeInFrameResult r = run_cycle(h, now, tag_for(i), true, kLoudSample);
    CHECK(!r.auto_stop_triggered);
    CHECK(!r.decision.interrupt);
    CHECK(r.decision.reason == BargeInReason::AecUnavailable);
    CHECK(r.observation.health == AecHealth::Unavailable);
    CHECK(r.observation.near_end == NearEnd::NearEnd);
    CHECK(!r.observation.reference_gap);
    CHECK_EQ(r.observation.reverse_generation, std::int64_t{1});
    CHECK_EQ(r.observation.reverse_generation, h.engine.referenceGeneration());
    CHECK_EQ(r.observation.near_end_duration_ms, static_cast<std::int64_t>(i * 10));
    CHECK(r.state_after == BargeInState::Disarmed);
    CHECK(h.engine.state() == BargeInState::Disarmed);
  }
  CHECK_EQ(h.engine.stateMachine().transition_count(), std::uint64_t{0});
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{0});
  CHECK(h.controller.stop_state() == StopState::Running);

  // Explicit stop remains effective (Disarmed -> Silent, stop_accepted).
  const std::uint64_t stop_ns = base + 25 * 10 * kMs;
  const auto receipt = h.control.accept_stop(h.controller, h.core, stop_ns,
                                             "non_voice_confirmation");
  CHECK(h.gate.trigger(stop_ns));
  h.engine.onExplicitStopAccepted(stop_ns);
  CHECK_EQ(receipt.accepted_ns, stop_ns);
  CHECK_EQ(receipt.submitted_frontier, 25ULL * kFrameSamples);
  CHECK(h.engine.state() == BargeInState::Silent);
  CHECK_EQ(h.engine.snapshot().explicit_stops, std::uint64_t{1});
  CHECK_EQ(h.engine.transitions().size(), std::uint64_t{1});
  CHECK(h.engine.transitions()[0].from == BargeInState::Disarmed &&
        h.engine.transitions()[0].to == BargeInState::Silent &&
        h.engine.transitions()[0].event == "stop_accepted");

  const std::uint64_t drain_ns = stop_ns + 3 * kMs;
  std::array<std::uint8_t, 4096> drain_buf{};
  CHECK(h.gate.drain_cycle(drain_buf.data(), drain_buf.size(), drain_ns));
  CHECK(h.gate.drain_complete());
  CHECK(h.control.record_physical_silence(drain_ns, "external_loopback", h.gate, h.core,
                                          h.submitter.submitted_frames()));
  CHECK(h.control.snapshot().physical_silence.has_value());
}

TEST(e2e_reference_gap_stays_armed_and_recovers_after_reference_resumes) {
  BargeInEngineConfig config;
  config.gap.max_missing_frames = 20;
  config.gap.max_drift_ns = 0;  // isolate dropout rule 1 from drift rule 3
  EngineHarness h(config);
  const std::uint64_t base = 30'000'000'000ULL;

  // Arm with converged AEC + silent evidence (no near-end yet).
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::Silence));
  h.engine.beginPlayback(base);
  BargeInFrameResult r = run_cycle(h, base, tag_for(0), true, kSilentSample);
  CHECK(r.decision.reason == BargeInReason::NoNearEnd);
  CHECK(r.state_after == BargeInState::Armed);
  CHECK(!r.observation.reference_gap);

  // Stop writing reference frames while capture keeps flowing with silence.
  // 19 capture frames without a reference write stay below the 20-frame gap;
  // the 20th raises reference_gap (docs/22 rule 1).
  for (int missing = 1; missing <= 20; ++missing) {
    const std::uint64_t now = base + static_cast<std::uint64_t>(missing) * 10 * kMs;
    BargeInFrameResult gap_frame =
        run_cycle(h, now, tag_for(missing), /*write_ref=*/false, kSilentSample);
    CHECK_EQ(gap_frame.observation.reverse_generation, std::int64_t{1});
    CHECK(gap_frame.observation.near_end == NearEnd::Silence);
    if (missing <= 19) {
      CHECK(!gap_frame.observation.reference_gap);
      CHECK(gap_frame.decision.reason == BargeInReason::NoNearEnd);
    } else {
      CHECK(gap_frame.observation.reference_gap);
      CHECK(gap_frame.decision.reason == BargeInReason::ReferenceGap);
    }
    CHECK(gap_frame.state_after == BargeInState::Armed);
  }
  CHECK(h.engine.gapDetector().reference_gap());
  CHECK_EQ(h.engine.gapDetector().gap_episodes(), std::uint64_t{1});
  CHECK_EQ(h.engine.stateMachine().transition_count(), std::uint64_t{1});  // only arming

  // During the gap, sustained NEAR_END evidence (>= min_duration_ms) is still
  // refused with REFERENCE_GAP: no CANDIDATE / STOPPING transition, no stop.
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd));
  for (int i = 1; i <= 16; ++i) {
    const std::uint64_t now = base + static_cast<std::uint64_t>(20 + i) * 10 * kMs;
    BargeInFrameResult gap_near = run_cycle(h, now, tag_for(40 + i), false, kLoudSample);
    CHECK(gap_near.observation.near_end == NearEnd::NearEnd);
    CHECK(gap_near.observation.reference_gap);
    CHECK_EQ(gap_near.observation.near_end_duration_ms, static_cast<std::int64_t>(i * 10));
    CHECK(!gap_near.decision.interrupt);
    CHECK(gap_near.decision.reason == BargeInReason::ReferenceGap);
    CHECK(gap_near.state_after == BargeInState::Armed);
  }
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{0});
  CHECK(h.engine.state() == BargeInState::Armed);

  // Reference writes resume: the gap clears, but docs/22/23 require recovery
  // through reset(reverse_generation+1) before new evidence can arm the gate.
  const std::uint64_t recover_ns = base + 37 * 10 * kMs;
  BargeInFrameResult recovered = run_cycle(h, recover_ns, tag_for(99), true, kLoudSample);
  CHECK_EQ(h.provider.reset_count(), std::uint64_t{1});
  CHECK_EQ(h.provider.last_reset_reason(), std::string("reference_gap_recovery"));
  CHECK_EQ(h.engine.referenceGeneration(), std::int64_t{2});
  CHECK_EQ(h.engine.snapshot().aec_resets, std::uint64_t{1});
  // The reset raises the rule-4 gap and clears the duration/pre-reset evidence.
  CHECK(recovered.observation.reference_gap);
  CHECK_EQ(h.provider.reverse_generation(), std::int64_t{1});
  CHECK_EQ(recovered.observation.reverse_generation, std::int64_t{1});
  CHECK_EQ(recovered.observation.near_end_duration_ms, std::int64_t{10});
  CHECK(!recovered.decision.interrupt);
  CHECK(recovered.decision.reason == BargeInReason::ReferenceGap);
  CHECK(!recovered.auto_stop_triggered);
  CHECK(recovered.state_after == BargeInState::Disarmed);
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{0});

  // A new playback generation (2) delivers gen-2 references; the post-reset
  // gap clears without a second reset, and new evidence re-arms the machine.
  h.generation.store(2, std::memory_order_release);
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd, 2));
  const std::uint64_t first_gen2_ns = base + 38 * 10 * kMs;
  BargeInFrameResult first_gen2 =
      run_cycle(h, first_gen2_ns, tag_for(100), true, kLoudSample);
  CHECK_EQ(h.provider.reset_count(), std::uint64_t{1});
  CHECK_EQ(h.engine.referenceGeneration(), std::int64_t{2});
  CHECK(!first_gen2.observation.reference_gap);
  CHECK_EQ(first_gen2.observation.reverse_generation, std::int64_t{2});
  CHECK_EQ(first_gen2.observation.near_end_duration_ms, std::int64_t{20});
  CHECK(first_gen2.decision.reason == BargeInReason::TooShort);
  CHECK(first_gen2.state_after == BargeInState::Candidate);

  std::uint64_t stop_ns = 0;
  for (int i = 3; i <= 15; ++i) {
    stop_ns = base + static_cast<std::uint64_t>(36 + i) * 10 * kMs;
    BargeInFrameResult r = run_cycle(h, stop_ns, tag_for(100 + i), true, kLoudSample);
    CHECK_EQ(r.observation.reverse_generation, std::int64_t{2});
    CHECK_EQ(r.observation.near_end_duration_ms, static_cast<std::int64_t>(i * 10));
    if (i < 15) {
      CHECK(r.decision.reason == BargeInReason::TooShort);
    } else {
      CHECK(r.decision.interrupt);
      CHECK(r.decision.reason == BargeInReason::Ok);
      CHECK(r.auto_stop_triggered);
      CHECK(r.state_after == BargeInState::Stopping);
    }
  }
  CHECK_EQ(h.provider.reset_count(), std::uint64_t{1});
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{1});
}

// Regression: a capture discontinuity inside a single-generation continuous
// playback raises reference_gap; the recovery reset advances the AEC epoch
// (reverse_generation+1) while the playback stream keeps the same P5 playback
// generation. Post-reset reference writes (written after the reset, purged
// queue) must clear the rule-4 gap and re-arm the gate; pre-reset evidence
// stays rejected as REVERSE_GENERATION_MISMATCH.
TEST(e2e_reference_gap_recovery_same_playback_generation) {
  BargeInEngineConfig config;
  config.gap.max_missing_frames = 20;
  config.gap.max_drift_ns = 0;
  EngineHarness h(config);
  const std::uint64_t base = 120'000'000'000ULL;
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::Silence));
  h.engine.beginPlayback(base);
  BargeInFrameResult armed = run_cycle(h, base, tag_for(0), true, kSilentSample);
  CHECK(armed.state_after == BargeInState::Armed);
  CHECK(!armed.observation.reference_gap);
  CHECK_EQ(armed.observation.reverse_generation, std::int64_t{1});

  // Capture discontinuity during playback: gap raised, gate fails closed.
  const std::uint64_t disc_ns = base + 10 * kMs;
  CHECK(submit_and_write(h, tag_for(1), disc_ns));
  AecAudioFrame disc_cap = make_capture(1, disc_ns, kSilentSample);
  disc_cap.header.discontinuity = true;
  BargeInFrameResult disc = h.engine.processCapture(disc_cap, disc_ns);
  CHECK(disc.observation.reference_gap);
  CHECK(disc.decision.reason == BargeInReason::ReferenceGap);
  CHECK(!disc.decision.interrupt);
  CHECK(disc.state_after == BargeInState::Armed);

  // Reference writes resume in the SAME playback generation (h.generation
  // stays 1): the gap clears and recovery runs reset(reverse_generation+1).
  const std::uint64_t reset_ns = base + 20 * kMs;
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd, 1));
  BargeInFrameResult reset_frame = run_cycle(h, reset_ns, tag_for(2), true, kSilentSample);
  CHECK_EQ(h.provider.reset_count(), std::uint64_t{1});
  CHECK_EQ(h.provider.last_reset_reason(), std::string("reference_gap_recovery"));
  CHECK_EQ(h.engine.referenceGeneration(), std::int64_t{2});
  CHECK_EQ(h.engine.snapshot().aec_resets, std::uint64_t{1});
  CHECK(reset_frame.observation.reference_gap);
  CHECK_EQ(reset_frame.observation.reverse_generation, std::int64_t{1});
  CHECK(!reset_frame.decision.interrupt);

  // Pre-reset provider evidence (gen 1) is refused even though the post-reset
  // reference stream has the same playback generation.
  const std::uint64_t stale_ns = base + 30 * kMs;
  BargeInFrameResult stale = run_cycle(h, stale_ns, tag_for(3), true, kLoudSample);
  CHECK(!stale.observation.reference_gap);
  CHECK_EQ(stale.observation.reverse_generation, std::int64_t{1});
  CHECK(!stale.decision.interrupt);
  CHECK(stale.decision.reason == BargeInReason::ReverseGenerationMismatch);
  CHECK_EQ(h.provider.reset_count(), std::uint64_t{1});

  // Fresh post-reset reference frames (still P5 generation 1) are stamped to
  // the new AEC epoch, clear the gap WITHOUT a second reset, and the gate
  // re-arms once provider evidence carries the new generation.
  const std::uint64_t same_gen_ns = base + 40 * kMs;
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd, 2));
  BargeInFrameResult same_gen = run_cycle(h, same_gen_ns, tag_for(4), true, kLoudSample);
  CHECK_EQ(h.provider.reset_count(), std::uint64_t{1});
  CHECK_EQ(h.engine.referenceGeneration(), std::int64_t{2});
  CHECK(h.engine.referenceReady());
  CHECK_EQ(h.provider.last_reference_generation(), std::uint64_t{2});
  CHECK(!same_gen.observation.reference_gap);
  CHECK_EQ(same_gen.observation.reverse_generation, std::int64_t{2});
  CHECK(same_gen.decision.reason == BargeInReason::TooShort);
  CHECK(same_gen.state_after == BargeInState::Candidate);

  BargeInFrameResult last = same_gen;
  for (int i = 5; i <= 22 && !last.auto_stop_triggered; ++i) {
    const std::uint64_t now = base + static_cast<std::uint64_t>(30 + i * 10) * kMs;
    last = run_cycle(h, now, tag_for(100 + i), true, kLoudSample);
    CHECK_EQ(h.provider.reset_count(), std::uint64_t{1});
    CHECK_EQ(h.provider.last_reference_generation(), std::uint64_t{2});
    CHECK(!last.observation.reference_gap);
    CHECK_EQ(last.observation.reverse_generation, std::int64_t{2});
  }
  CHECK(last.auto_stop_triggered);
  CHECK(last.decision.interrupt);
  CHECK(last.decision.reason == BargeInReason::Ok);
  CHECK(last.state_after == BargeInState::Stopping);
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{1});
}

// F1 (CODING_STANDARDS §8): the observation carries the provider's own evidence
// generation; stale provider evidence fails closed with
// REVERSE_GENERATION_MISMATCH instead of being re-stamped with the engine's
// current generation.
TEST(e2e_provider_stale_reverse_generation_is_refused_as_mismatch) {
  EngineHarness h;
  const std::uint64_t base = 100'000'000'000ULL;
  int stop_action_calls = 0;
  h.engine.setStopAction([&](std::uint64_t) { ++stop_action_calls; });
  h.engine.beginPlayback(base);
  // Provider says CONVERGED + sustained NEAR_END, but its evidence is from the
  // stale generation 0 while the engine's current reference generation is 1.
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd, 0));
  for (int i = 1; i <= 16; ++i) {
    const std::uint64_t now = base + static_cast<std::uint64_t>(i - 1) * 10 * kMs;
    BargeInFrameResult r = run_cycle(h, now, tag_for(i), true, kLoudSample);
    CHECK(!r.observation.reference_gap);
    CHECK_EQ(r.observation.reverse_generation, std::int64_t{0});
    CHECK(!r.decision.interrupt);
    CHECK(r.decision.reason == BargeInReason::ReverseGenerationMismatch);
    CHECK(!r.auto_stop_triggered);
    CHECK(r.state_after == BargeInState::Armed);
    CHECK(h.engine.stateMachine().transition_count() == std::uint64_t{1});
    CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{0});
  }
  CHECK_EQ(stop_action_calls, 0);
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{0});
  CHECK(h.engine.stateMachine().transition_count() == std::uint64_t{1});
  CHECK(validateAecObservation(h.engine.lastObservation()).empty());

  // Provider evidence advances to the current generation -> the same sustained
  // NEAR_END now reaches OK and triggers the auto stop (falsifiable mismatch).
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd, 1));
  const std::uint64_t now = base + 16 * 10 * kMs;
  BargeInFrameResult r = run_cycle(h, now, tag_for(17), true, kLoudSample);
  CHECK(r.decision.interrupt);
  CHECK(r.decision.reason == BargeInReason::Ok);
  CHECK(r.auto_stop_triggered);
  CHECK(r.state_after == BargeInState::Stopping);
  CHECK_EQ(stop_action_calls, 1);
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{1});
}

// S-2: reference-gap recovery resets are rate limited to 3 per minute
// (docs/05 AEC machine Retry). The fourth recovery within the window performs
// no reset (provider/gen untouched) and keeps the gate suppressed; once the
// window allows a reset, recovery proceeds.
TEST(e2e_reference_gap_recovery_reset_rate_limited) {
  BargeInEngineConfig config;
  config.gap.max_missing_frames = 1;  // one missing reference frame raises gap
  config.gap.max_drift_ns = 0;
  EngineHarness h(config);
  const std::uint64_t base = 110'000'000'000ULL;
  std::uint64_t now = base;
  h.engine.beginPlayback(base);

  auto inject = [&](NearEnd near_end) {
    h.provider.injectObservation(
        obs(AecHealth::Converged, near_end, h.engine.referenceGeneration()));
  };
  inject(NearEnd::Silence);

  std::uint64_t first_reset_ns = 0;
  for (int cycle = 1; cycle <= 3; ++cycle) {
    // Clean reference frame (ready, no gap).
    BargeInFrameResult clean = run_cycle(h, now, tag_for(cycle), true, kSilentSample);
    CHECK(!clean.observation.reference_gap);
    CHECK_EQ(h.engine.referenceGeneration(), static_cast<std::int64_t>(cycle));
    now += 10 * kMs;

    // Drop the reference for one frame -> gap raised, gate fails closed.
    BargeInFrameResult gap_frame =
        run_cycle(h, now, tag_for(10 + cycle), false, kSilentSample);
    CHECK(gap_frame.observation.reference_gap);
    CHECK(gap_frame.decision.reason == BargeInReason::ReferenceGap);
    now += 10 * kMs;

    // Reference resumes -> recovery reset (provider.reset + generation+1).
    BargeInFrameResult recovered =
        run_cycle(h, now, tag_for(20 + cycle), true, kSilentSample);
    CHECK_EQ(h.provider.reset_count(), static_cast<std::uint64_t>(cycle));
    CHECK_EQ(h.provider.last_reset_reason(), std::string("reference_gap_recovery"));
    CHECK_EQ(h.engine.referenceGeneration(), static_cast<std::int64_t>(cycle + 1));
    CHECK_EQ(h.engine.snapshot().aec_resets, static_cast<std::uint64_t>(cycle));
    CHECK(recovered.observation.reference_gap);
    if (cycle == 1) first_reset_ns = now;
    now += 10 * kMs;

    // New playback generation delivers the post-reset reference; no second
    // reset for the reset-induced rule-4 gap.
    h.generation.store(static_cast<std::uint64_t>(cycle + 1),
                       std::memory_order_release);
    inject(NearEnd::Silence);
    BargeInFrameResult after =
        run_cycle(h, now, tag_for(30 + cycle), true, kSilentSample);
    CHECK_EQ(h.provider.reset_count(), static_cast<std::uint64_t>(cycle));
    CHECK(!after.observation.reference_gap);
    CHECK_EQ(after.observation.reverse_generation,
             static_cast<std::int64_t>(cycle + 1));
    now += 10 * kMs;
  }

  // Fourth gap episode within the same minute: reset is refused and evidence
  // stays suppressed even with sustained NEAR_END.
  BargeInFrameResult clean = run_cycle(h, now, tag_for(40), true, kLoudSample);
  CHECK(!clean.observation.reference_gap);
  CHECK_EQ(h.engine.referenceGeneration(), std::int64_t{4});
  now += 10 * kMs;
  BargeInFrameResult gap_frame = run_cycle(h, now, tag_for(41), false, kLoudSample);
  CHECK(gap_frame.observation.reference_gap);
  CHECK(gap_frame.decision.reason == BargeInReason::ReferenceGap);
  now += 10 * kMs;
  BargeInFrameResult limited =
      run_cycle(h, now, tag_for(42), true, kLoudSample);
  CHECK_EQ(h.provider.reset_count(), std::uint64_t{3});
  CHECK_EQ(h.engine.referenceGeneration(), std::int64_t{4});
  CHECK_EQ(h.engine.snapshot().aec_resets, std::uint64_t{3});
  CHECK(h.engine.snapshot().aec_reset_rate_limited >= std::uint64_t{1});
  CHECK(limited.observation.reference_gap);
  CHECK(!limited.decision.interrupt);
  CHECK(limited.decision.reason == BargeInReason::ReferenceGap);
  CHECK(!limited.auto_stop_triggered);
  now += 10 * kMs;
  for (int i = 0; i < 20; ++i) {
    inject(NearEnd::NearEnd);
    BargeInFrameResult r = run_cycle(h, now, tag_for(50 + i), true, kLoudSample);
    CHECK(r.observation.reference_gap);
    CHECK(!r.decision.interrupt);
    CHECK(r.decision.reason == BargeInReason::ReferenceGap);
    CHECK(!r.auto_stop_triggered);
    now += 10 * kMs;
  }
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{0});
  CHECK_EQ(h.provider.reset_count(), std::uint64_t{3});

  // Once the 60 s window admits another reset, the pending recovery runs.
  now = first_reset_ns + 61'000ULL * kMs;
  BargeInFrameResult resumed = run_cycle(h, now, tag_for(80), true, kLoudSample);
  CHECK_EQ(h.provider.reset_count(), std::uint64_t{4});
  CHECK_EQ(h.engine.referenceGeneration(), std::int64_t{5});
  CHECK_EQ(h.engine.snapshot().aec_resets, std::uint64_t{4});
  CHECK(resumed.observation.reference_gap);
  CHECK(!resumed.decision.interrupt);
  CHECK(resumed.decision.reason == BargeInReason::ReferenceGap);
}

TEST(e2e_armed_disarms_when_aec_not_converged) {
  EngineHarness h;
  const std::uint64_t base = 40'000'000'000ULL;
  h.engine.beginPlayback(base);
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::Silence));
  BargeInFrameResult armed = run_cycle(h, base, tag_for(0), true, kSilentSample);
  CHECK(armed.state_after == BargeInState::Armed);

  // AEC degrades while playback continues: ARMED -> DISARMED (aec_not_converged)
  // and NEAR_END evidence cannot auto interrupt.
  h.provider.injectObservation(obs(AecHealth::Degraded, NearEnd::NearEnd));
  for (int i = 1; i <= 20; ++i) {
    const std::uint64_t now = base + static_cast<std::uint64_t>(i) * 10 * kMs;
    BargeInFrameResult r = run_cycle(h, now, tag_for(i), true, kLoudSample);
    CHECK(!r.auto_stop_triggered);
    CHECK(!r.decision.interrupt);
    CHECK(r.decision.reason == BargeInReason::AecNotConverged);
    CHECK(r.observation.health == AecHealth::Degraded);
    CHECK(r.observation.near_end == NearEnd::NearEnd);
    CHECK(r.state_after == BargeInState::Disarmed);
  }
  CHECK_EQ(h.engine.transitions().size(), std::uint64_t{2});
  CHECK(h.engine.transitions()[1].from == BargeInState::Armed &&
        h.engine.transitions()[1].to == BargeInState::Disarmed &&
        h.engine.transitions()[1].event == "aec_not_converged");
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{0});
}

TEST(e2e_reverse_generation_matches_reference_and_reset_invalidates_evidence) {
  EngineHarness h;
  const std::uint64_t base = 50'000'000'000ULL;
  h.engine.beginPlayback(base);
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd));

  for (int i = 1; i <= 5; ++i) {
    const std::uint64_t now = base + static_cast<std::uint64_t>(i - 1) * 10 * kMs;
    BargeInFrameResult r = run_cycle(h, now, tag_for(i), true, kLoudSample);
    CHECK_EQ(r.observation.reverse_generation, std::int64_t{1});
    CHECK_EQ(h.engine.referenceGeneration(), std::int64_t{1});
    CHECK(r.observation.reverse_generation == h.engine.referenceGeneration());
    CHECK(validateAecObservation(r.observation).empty());
  }
  CHECK(h.engine.state() == BargeInState::Candidate);
  const AecObservation stale = h.engine.lastObservation();
  CHECK_EQ(stale.reverse_generation, std::int64_t{1});
  CHECK_EQ(stale.near_end_duration_ms, std::int64_t{50});

  // AEC reset invalidates pre-reset evidence (TEST-BRG-006): reference
  // generation advances and the old observation is refused.
  const std::uint64_t reset_ns = base + 50 * kMs;
  h.engine.resetAec("device_change", reset_ns);
  CHECK_EQ(h.provider.reset_count(), std::uint64_t{1});
  CHECK_EQ(h.engine.referenceGeneration(), std::int64_t{2});
  CHECK(h.engine.state() == BargeInState::Disarmed);
  BargeInContext stale_ctx;
  stale_ctx.playing = h.engine.playing();
  stale_ctx.reference_generation = h.engine.referenceGeneration();
  stale_ctx.min_duration_ms = 150;
  const BargeInDecision stale_decision = decideBargeIn(stale, stale_ctx);
  CHECK(!stale_decision.interrupt);
  CHECK(stale_decision.reason == BargeInReason::ReverseGenerationMismatch);

  // Playback generation advances to 2; until a gen-2 reference is written the
  // observation is a reference gap, and then evidence carries generation 2.
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd, 2));
  h.generation.store(2, std::memory_order_release);
  const std::uint64_t gap_ns = reset_ns + 10 * kMs;
  BargeInFrameResult before_ref = run_cycle(h, gap_ns, tag_for(50), false, kLoudSample);
  CHECK_EQ(before_ref.observation.reverse_generation, std::int64_t{2});
  CHECK(before_ref.observation.reference_gap);
  CHECK(before_ref.decision.reason == BargeInReason::ReferenceGap);
  CHECK(before_ref.state_after == BargeInState::Disarmed);
  // resetAec() cleared the pre-reset 50 ms duration: this is the first frame
  // of the new evidence generation.
  CHECK_EQ(before_ref.observation.near_end_duration_ms, std::int64_t{10});

  const std::uint64_t gen2_ns = reset_ns + 20 * kMs;
  BargeInFrameResult first_gen2 = run_cycle(h, gen2_ns, tag_for(51), true, kLoudSample);
  CHECK(!first_gen2.observation.reference_gap);
  CHECK_EQ(first_gen2.observation.reverse_generation, std::int64_t{2});
  CHECK(first_gen2.observation.reverse_generation == h.engine.referenceGeneration());
  CHECK_EQ(first_gen2.observation.near_end_duration_ms, std::int64_t{20});
  CHECK(first_gen2.state_after == BargeInState::Candidate);
  // The reset-induced rule-4 gap clearing did not issue a second reset.
  CHECK_EQ(h.provider.reset_count(), std::uint64_t{1});

  std::uint64_t stop_ns = gen2_ns;
  for (int i = 3; i <= 15; ++i) {
    stop_ns = gen2_ns + static_cast<std::uint64_t>(i - 2) * 10 * kMs;
    BargeInFrameResult r = run_cycle(h, stop_ns, tag_for(51 + i), true, kLoudSample);
    CHECK_EQ(r.observation.reverse_generation, std::int64_t{2});
    CHECK_EQ(r.observation.near_end_duration_ms, static_cast<std::int64_t>(i * 10));
    if (i < 15) {
      CHECK(r.decision.reason == BargeInReason::TooShort);
    } else {
      CHECK(r.decision.interrupt);
      CHECK(r.decision.reason == BargeInReason::Ok);
      CHECK(r.auto_stop_triggered);
      CHECK(r.state_after == BargeInState::Stopping);
    }
  }
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{1});
  CHECK_EQ(h.engine.lastObservation().reverse_generation, std::int64_t{2});
}

TEST(e2e_explicit_stop_is_effective_mid_candidate_and_during_stopping) {
  // Candidate -> Silent on explicit stop (auto interrupt never fires).
  {
    EngineHarness h;
    const std::uint64_t base = 60'000'000'000ULL;
    h.engine.beginPlayback(base);
    h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd));
    for (int i = 1; i <= 5; ++i) {
      const std::uint64_t now = base + static_cast<std::uint64_t>(i - 1) * 10 * kMs;
      BargeInFrameResult r = run_cycle(h, now, tag_for(i), true, kLoudSample);
      CHECK(r.state_after == BargeInState::Candidate);
    }
    CHECK(h.engine.state() == BargeInState::Candidate);

    const std::uint64_t stop_ns = base + 60 * kMs;
    const auto receipt =
        h.control.accept_stop(h.controller, h.core, stop_ns, "non_voice_confirmation");
    h.engine.onExplicitStopAccepted(stop_ns);
    CHECK_EQ(receipt.accepted_ns, stop_ns);
    CHECK_EQ(receipt.submitted_frontier, 5ULL * kFrameSamples);
    CHECK(h.engine.state() == BargeInState::Silent);
    CHECK_EQ(h.engine.snapshot().explicit_stops, std::uint64_t{1});
    CHECK_EQ(h.engine.transitions().size(), std::uint64_t{3});
    CHECK(h.engine.transitions()[2].from == BargeInState::Candidate &&
          h.engine.transitions()[2].to == BargeInState::Silent &&
          h.engine.transitions()[2].event == "stop_accepted");
    // Repeated stop is idempotent: no extra transition or counter increment.
    h.engine.onExplicitStopAccepted(stop_ns + 1 * kMs);
    CHECK(h.engine.state() == BargeInState::Silent);
    CHECK_EQ(h.engine.snapshot().explicit_stops, std::uint64_t{1});
    CHECK_EQ(h.engine.transitions().size(), std::uint64_t{3});
    CHECK(!h.engine.onPhysicalSilence(stop_ns + 2 * kMs));
    CHECK_EQ(h.engine.snapshot().physical_silences, std::uint64_t{0});
  }

  // Stopping -> Silent on explicit stop (stop accepted directly counts as SILENT).
  {
    EngineHarness h;
    const std::uint64_t base = 70'000'000'000ULL;
    std::uint64_t auto_stop_ns = 0;
    h.engine.setStopAction([&](std::uint64_t now_ns) {
      auto_stop_ns = now_ns;
      h.control.accept_stop(h.controller, h.core, now_ns, "barge_in_gate");
      h.gate.trigger(now_ns);
    });
    h.engine.beginPlayback(base);
    h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd));
    for (int i = 1; i <= 15; ++i) {
      const std::uint64_t now = base + static_cast<std::uint64_t>(i - 1) * 10 * kMs;
      BargeInFrameResult r = run_cycle(h, now, tag_for(i), true, kLoudSample);
      if (i < 15) {
        CHECK(r.state_after == BargeInState::Candidate);
      } else {
        CHECK(r.state_after == BargeInState::Stopping);
      }
    }
    CHECK_EQ(auto_stop_ns, base + 140 * kMs);
    CHECK(h.engine.state() == BargeInState::Stopping);
    h.engine.onExplicitStopAccepted(auto_stop_ns + 1 * kMs);
    CHECK(h.engine.state() == BargeInState::Silent);
    CHECK_EQ(h.engine.transitions().size(), std::uint64_t{4});
    CHECK(h.engine.transitions()[3].from == BargeInState::Stopping &&
          h.engine.transitions()[3].to == BargeInState::Silent &&
          h.engine.transitions()[3].event == "stop_accepted");
  }
}

TEST(e2e_candidate_timeout_warns_through_engine_snapshot) {
  BargeInEngineConfig config;
  config.min_duration_ms = 2000;  // well past the docs/05 CANDIDATE 1 s timeout
  EngineHarness h(config);
  const std::uint64_t base = 90'000'000'000ULL;
  h.engine.beginPlayback(base);
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd));
  for (int i = 1; i <= 101; ++i) {
    const std::uint64_t now = base + static_cast<std::uint64_t>(i - 1) * 10 * kMs;
    BargeInFrameResult r = run_cycle(h, now, tag_for(i), true, kLoudSample);
    CHECK(!r.auto_stop_triggered);
    CHECK(!r.decision.interrupt);
    CHECK(r.decision.reason == BargeInReason::TooShort);
    CHECK(r.state_after == BargeInState::Candidate);
    if (i == 100) {
      CHECK_EQ(h.engine.snapshot().candidate_timeout_warnings, std::uint64_t{0});
    }
  }
  CHECK_EQ(h.engine.snapshot().candidate_timeout_warnings, std::uint64_t{1});
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{0});
  CHECK_EQ(h.engine.lastObservation().near_end_duration_ms, std::int64_t{1010});
}

TEST(e2e_new_playback_after_silent_rearms) {
  EngineHarness h;
  const std::uint64_t base = 80'000'000'000ULL;
  h.engine.beginPlayback(base);
  h.provider.injectObservation(obs(AecHealth::Converged, NearEnd::NearEnd));
  for (int i = 1; i <= 15; ++i) {
    const std::uint64_t now = base + static_cast<std::uint64_t>(i - 1) * 10 * kMs;
    BargeInFrameResult r = run_cycle(h, now, tag_for(i), true, kLoudSample);
    if (i < 15) {
      CHECK(r.state_after == BargeInState::Candidate);
    } else {
      CHECK(r.auto_stop_triggered);
      CHECK(r.state_after == BargeInState::Stopping);
    }
  }
  CHECK(h.engine.onPhysicalSilence(base + 150 * kMs));
  CHECK(h.engine.state() == BargeInState::Silent);
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{1});
  CHECK_EQ(h.engine.transitions().size(), std::uint64_t{4});

  // A new playback session goes SILENT -> DISARMED on playback_started and then
  // DISARMED -> ARMED once AEC is converged and a reference frame is ready.
  h.engine.setPlaybackIdle(true);
  const std::uint64_t next_base = base + 1'000 * kMs;
  h.engine.beginPlayback(next_base);
  CHECK(h.engine.state() == BargeInState::Disarmed);
  BargeInFrameResult rearmed = run_cycle(h, next_base, tag_for(30), true, kLoudSample);
  CHECK(rearmed.state_after == BargeInState::Candidate);
  CHECK_EQ(rearmed.observation.near_end_duration_ms, std::int64_t{10});
  CHECK_EQ(h.engine.transitions().size(), std::uint64_t{7});
  CHECK(h.engine.transitions()[4].from == BargeInState::Silent &&
        h.engine.transitions()[4].to == BargeInState::Disarmed &&
        h.engine.transitions()[4].event == "playback_started");
  CHECK(h.engine.transitions()[5].from == BargeInState::Disarmed &&
        h.engine.transitions()[5].to == BargeInState::Armed &&
        h.engine.transitions()[5].event == "playback_started&aec_converged");
  CHECK(h.engine.transitions()[6].from == BargeInState::Armed &&
        h.engine.transitions()[6].to == BargeInState::Candidate &&
        h.engine.transitions()[6].event == "near_end");

  // The new session reaches its own auto stop after min_duration_ms (150 ms).
  for (int i = 2; i <= 15; ++i) {
    const std::uint64_t now = next_base + static_cast<std::uint64_t>(i - 1) * 10 * kMs;
    BargeInFrameResult r = run_cycle(h, now, tag_for(30 + i), true, kLoudSample);
    if (i < 15) {
      CHECK(!r.auto_stop_triggered);
    } else {
      CHECK(r.auto_stop_triggered);
      CHECK(r.decision.reason == BargeInReason::Ok);
      CHECK(r.state_after == BargeInState::Stopping);
    }
  }
  CHECK_EQ(h.engine.snapshot().auto_stops, std::uint64_t{2});
}

int main() { return diis::test::run_all(); }
