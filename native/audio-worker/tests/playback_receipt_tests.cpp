// Issue #75 (P6-V6) CI unit tests — PipeWire-free minimal StopReceipt and
// control-plane model: receipt fields come from the accepted instant, repeated
// stops are idempotent, accepted_ns is monotonic, physical silence is a
// separate fact referencing V5 cutoff/ledger counters, and the status snapshot
// degrades honestly when AEC or playback is unavailable.
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "frame_ring.h"
#include "playback_control.h"
#include "playback_controller.h"
#include "playback_drain_gate.h"
#include "playback_driver.h"
#include "test_framework.h"

using namespace diis::audio;
using namespace std::chrono_literals;

namespace {

struct Staging {
  std::vector<std::uint8_t> region;
  FrameRing ring;
  Staging()
      : region(FrameRing::required_bytes(kPlaybackRingFrames)),
        ring(region.data(), kPlaybackRingFrames) {
    FrameRing::init_region(region.data(), kPlaybackRingFrames);
  }
};

std::array<std::uint8_t, kFramePayloadBytes> make_frame(std::uint8_t marker) {
  std::array<std::uint8_t, kFramePayloadBytes> frame{};
  frame[0] = marker;
  return frame;
}

std::uint64_t write_frames(PlaybackSinkCore& core, int count, std::uint64_t first_ns) {
  PlaybackSinkCore::ConsumedFrame out{};
  std::uint64_t emitted = 0;
  for (int i = 0; i < count; ++i) {
    if (core.next_output_frame(out) != PlaybackSinkCore::Outcome::Emitted) break;
    core.mark_written(out, first_ns + static_cast<std::uint64_t>(i) * 10'000'000ULL);
    ++emitted;
  }
  return emitted;
}

constexpr std::uint64_t kDefaultQuantumBytes =
    1024ULL * kChannels * kBytesPerSample;
static_assert(kDefaultQuantumBytes == 4096);

}  // namespace

TEST(stop_receipt_fields_come_from_the_accepted_instant) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  PlaybackControl control("tx-0001", "s1", 0);

  const auto frame = make_frame(1);
  for (int i = 0; i < 10; ++i) {
    CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  }
  CHECK_EQ(write_frames(core, 4, 1'000'000ULL), 4ULL);
  const auto ledger = core.drain_ledger();
  CHECK_EQ(ledger.size(), 4ULL);
  CHECK_EQ(ledger.back().end_sample, 4ULL * kFrameSamples);  // 1920 samples written

  const std::uint64_t accepted_ns = 5'000'000'000ULL;
  const PlaybackStopReceipt receipt =
      control.accept_stop(ctl, core, accepted_ns, "non_voice_confirmation");
  CHECK_EQ(receipt.playback_tx_id, std::string("tx-0001"));
  CHECK_EQ(receipt.accepted_ns, accepted_ns);
  // The frontier is the device-written ledger end, not the 10 submitted frames
  // (6 frames are still resident and never reach the device after stop).
  CHECK_EQ(receipt.submitted_frontier, ledger.back().end_sample);
  CHECK_EQ(receipt.submitted_frontier, 4ULL * kFrameSamples);

  CHECK(ctl.stop_state() == StopState::StopAccepted);
  const auto after = make_frame(2);
  CHECK_EQ(sub.submit_frame(after.data(), after.size(), 50ms), SubmitResult::Stopped);

  const auto snap = control.snapshot();
  CHECK(!snap.playing);
  CHECK_EQ(snap.gate_reason, std::string("NOT_PLAYING"));
  CHECK(snap.stop_receipt.has_value());
  CHECK_EQ(snap.stop_receipt->accepted_ns, accepted_ns);
  CHECK_EQ(snap.stop_receipt->submitted_frontier, 4ULL * kFrameSamples);
  CHECK(snap.last_stop_source.has_value());
  CHECK_EQ(*snap.last_stop_source, std::string("non_voice_confirmation"));
  CHECK(!snap.physical_silence.has_value());

  auto events = control.drain_events();
  CHECK_EQ(events.size(), 1ULL);
  CHECK(events[0].kind == PlaybackControlEventKind::StopAccepted);
  CHECK_EQ(events[0].playback_tx_id, std::string("tx-0001"));
  CHECK_EQ(events[0].accepted_ns, accepted_ns);
  CHECK_EQ(events[0].submitted_frontier, 4ULL * kFrameSamples);
  // Events are delivered once by drain_events().
  CHECK_EQ(control.drain_events().size(), 0ULL);
}

TEST(repeated_stop_is_idempotent_and_accepted_ns_is_monotonic) {
  Staging st1;
  PlaybackController ctl1(st1.ring);
  std::atomic<std::uint64_t> gen1{1};
  BackpressureSubmitter sub1(ctl1, st1.ring, gen1);
  PlaybackSinkCore core1(st1.ring, gen1);
  PlaybackControl control1("tx-a", "s1", 0);
  const auto frame = make_frame(3);
  for (int i = 0; i < 5; ++i) {
    CHECK_EQ(sub1.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  }
  CHECK_EQ(write_frames(core1, 3, 100'000ULL), 3ULL);

  const auto first = control1.accept_stop(ctl1, core1, 10'000ULL, "non_voice_confirmation");
  const auto repeated = control1.accept_stop(ctl1, core1, 99'000ULL, "other_source");
  CHECK_EQ(repeated.playback_tx_id, first.playback_tx_id);
  CHECK_EQ(repeated.accepted_ns, first.accepted_ns);
  CHECK_EQ(repeated.submitted_frontier, first.submitted_frontier);
  CHECK_EQ(control1.drain_events().size(), 1ULL);  // no duplicate event
  CHECK_EQ(*control1.snapshot().last_stop_source,
           std::string("non_voice_confirmation"));  // first source wins

  // A fresh session has its own receipt; with a later monotonic instant the
  // accepted_ns never regresses.
  Staging st2;
  PlaybackController ctl2(st2.ring);
  std::atomic<std::uint64_t> gen2{1};
  BackpressureSubmitter sub2(ctl2, st2.ring, gen2);
  PlaybackSinkCore core2(st2.ring, gen2);
  PlaybackControl control2("tx-b", "s1", 0);
  for (int i = 0; i < 4; ++i) {
    CHECK_EQ(sub2.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  }
  CHECK_EQ(write_frames(core2, 2, 200'000ULL), 2ULL);
  const auto second = control2.accept_stop(ctl2, core2, 20'000ULL, "web_console");
  CHECK(second.accepted_ns > first.accepted_ns);
  CHECK_EQ(second.submitted_frontier, 2ULL * kFrameSamples);
  CHECK_EQ(*control2.snapshot().last_stop_source, std::string("web_console"));
}

TEST(physical_silence_is_separate_and_references_v5_cutoff_and_ledger) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  PlaybackDrainGate gate(ctl, core);
  PlaybackControl control("tx-cut", "s1", 0);

  const auto frame = make_frame(4);
  for (int i = 0; i < 20; ++i) {
    CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  }
  CHECK_EQ(write_frames(core, 4, 1'000'000ULL), 4ULL);

  // Physical silence before an accepted stop is not a valid fact.
  CHECK(!control.record_physical_silence(1'000'000ULL, "external_loopback", gate, core,
                                         sub.submitted_frames()));

  const std::uint64_t accepted_ns = 5'000'000'000ULL;
  const auto receipt = control.accept_stop(ctl, core, accepted_ns, "non_voice_confirmation");
  CHECK(gate.trigger(receipt.accepted_ns));

  std::array<std::uint8_t, kDefaultQuantumBytes> buf;
  buf.fill(0xAB);
  const std::uint64_t drain_done_ns = accepted_ns + 21'333'333ULL;
  CHECK(gate.drain_cycle(buf.data(), buf.size(), drain_done_ns));
  const std::uint64_t observed_ns = accepted_ns + 30'000'000ULL;

  // Wrong method and an observed instant earlier than accepted are rejected and
  // leave the physical-silence record empty.
  CHECK(!control.record_physical_silence(observed_ns, "bogus", gate, core, sub.submitted_frames()));
  CHECK(!control.record_physical_silence(accepted_ns - 1, "external_loopback", gate, core,
                                         sub.submitted_frames()));
  CHECK(!control.snapshot().physical_silence.has_value());

  CHECK(control.record_physical_silence(observed_ns, "external_loopback", gate, core,
                                        sub.submitted_frames()));
  CHECK(!control.record_physical_silence(observed_ns + 1, "device_reported", gate, core,
                                         sub.submitted_frames()));  // first fact wins

  const auto snap = control.snapshot();
  CHECK(snap.stop_receipt.has_value());
  CHECK_EQ(snap.stop_receipt->accepted_ns, accepted_ns);  // untouched by silence
  CHECK_EQ(snap.stop_receipt->submitted_frontier, 4ULL * kFrameSamples);
  CHECK(snap.physical_silence.has_value());
  const auto& ps = *snap.physical_silence;
  CHECK_EQ(ps.playback_tx_id, std::string("tx-cut"));
  CHECK_EQ(ps.method, std::string("external_loopback"));
  CHECK_EQ(ps.observed_ns, observed_ns);
  CHECK(ps.observed_ns != snap.stop_receipt->accepted_ns);
  CHECK_EQ(ps.drain_complete_ns, drain_done_ns);
  CHECK_EQ(ps.discarded_unwritten, 16ULL);
  CHECK_EQ(ps.drain_zero_frames,
           (kDefaultQuantumBytes + kFramePayloadBytes - 1) / kFramePayloadBytes);
  CHECK_EQ(ps.submitted_frames, 20ULL);
  CHECK_EQ(ps.written_frames, 4ULL);
  CHECK_EQ(ps.discarded_stale_frames, 0ULL);
  CHECK(ps.ledger_identity_ok);

  const auto events = control.drain_events();
  CHECK_EQ(events.size(), 2ULL);
  CHECK(events[0].kind == PlaybackControlEventKind::StopAccepted);
  CHECK(events[1].kind == PlaybackControlEventKind::PhysicalSilence);
  CHECK_EQ(events[1].playback_tx_id, std::string("tx-cut"));
  CHECK_EQ(events[1].observed_ns, observed_ns);
  CHECK_EQ(events[1].method, std::string("external_loopback"));
  CHECK_EQ(control.drain_events().size(), 0ULL);
}

TEST(snapshot_exposes_aec_near_end_gate_and_degrades_honestly) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  PlaybackSinkCore core(st.ring, gen);
  PlaybackControl control("tx-status", "session-9", 3);
  control.set_playing(true);

  auto snap = control.snapshot();
  CHECK(snap.has_session);
  CHECK(snap.playing);
  CHECK_EQ(snap.playback_tx_id, std::string("tx-status"));
  CHECK_EQ(snap.session_id, std::string("session-9"));
  CHECK_EQ(snap.epoch, 3ULL);
  CHECK_EQ(snap.aec_health, std::string("UNAVAILABLE"));
  CHECK_EQ(snap.near_end, std::string("UNKNOWN"));
  CHECK(!snap.reference_gap);
  CHECK_EQ(snap.reverse_generation, 0U);
  CHECK_EQ(snap.gate_reason, std::string("AEC_UNAVAILABLE"));
  CHECK(!snap.last_interrupt);
  CHECK_EQ(snap.barge_in_state, std::string("DISARMED"));
  for (std::uint64_t count : snap.reason_counts) CHECK_EQ(count, 0ULL);
  CHECK(!snap.stop_receipt.has_value());
  CHECK(!snap.physical_silence.has_value());
  CHECK(!snap.last_stop_source.has_value());

  // Barge-in state machine state: valid values accepted, bogus rejected.
  CHECK(control.set_barge_in_state("ARMED"));
  CHECK(!control.set_barge_in_state("BOGUS"));
  CHECK_EQ(control.snapshot().barge_in_state, std::string("ARMED"));

  CHECK(control.set_aec_observation("CONVERGED", "NEAR_END", false, 7));
  control.record_gate_decision(true, "OK");
  snap = control.snapshot();
  CHECK_EQ(snap.aec_health, std::string("CONVERGED"));
  CHECK_EQ(snap.near_end, std::string("NEAR_END"));
  CHECK_EQ(snap.reverse_generation, 7U);
  CHECK_EQ(snap.gate_reason, std::string("OK"));
  CHECK(snap.last_interrupt);
  CHECK_EQ(snap.barge_in_state, std::string("ARMED"));
  control.record_gate_decision(false, "TOO_SHORT");
  control.record_gate_decision(false, "NO_NEAR_END");
  control.record_gate_decision(false, "NO_NEAR_END");
  snap = control.snapshot();
  CHECK_EQ(snap.gate_reason, std::string("NO_NEAR_END"));
  CHECK(!snap.last_interrupt);
  const auto& names = barge_in_reason_names();
  CHECK_EQ(names.size(), 9ULL);
  std::uint64_t total_counts = 0;
  for (std::uint64_t count : snap.reason_counts) total_counts += count;
  CHECK_EQ(total_counts, 4ULL);
  CHECK_EQ(snap.reason_counts[0], 1ULL);  // OK
  CHECK_EQ(snap.reason_counts[6], 2ULL);  // NO_NEAR_END
  CHECK_EQ(snap.reason_counts[8], 1ULL);  // TOO_SHORT

  CHECK(control.set_aec_observation("DEGRADED", "ECHO_ONLY", true, 8));
  CHECK(control.set_barge_in_state("DISARMED"));
  control.record_gate_decision(false, "REFERENCE_GAP");
  snap = control.snapshot();
  CHECK_EQ(snap.aec_health, std::string("DEGRADED"));
  CHECK_EQ(snap.near_end, std::string("ECHO_ONLY"));
  CHECK(snap.reference_gap);
  CHECK_EQ(snap.gate_reason, std::string("REFERENCE_GAP"));
  CHECK_EQ(snap.barge_in_state, std::string("DISARMED"));
  CHECK_EQ(snap.reason_counts[4], 1ULL);  // REFERENCE_GAP (cumulative)
  CHECK(!snap.last_interrupt);

  CHECK(!control.set_aec_observation("BOGUS", "NEAR_END", false, 8));
  CHECK(!control.set_aec_observation("CONVERGED", "BOGUS", false, 8));
  CHECK_EQ(control.snapshot().aec_health, std::string("DEGRADED"));  // rejected update

  // No active playback: explicit play-state degradation keeps the gate honest.
  control.set_playing(false);
  snap = control.snapshot();
  CHECK(!snap.playing);
  (void)core;
}

int main() { return diis::test::run_all(); }
