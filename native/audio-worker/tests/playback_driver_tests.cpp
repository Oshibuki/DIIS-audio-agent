// Issue #62 (P5-V7) CI unit tests — PipeWire-free playback driver semantics:
// logical waterline backpressure gating (never drop-oldest), monotonic
// generation filtering, explicit-stop terminal semantics, frontier accounting.
// Real PipeWire output is verified only on the target machine (see
// scripts/acceptance/tts-playback-selftest.sh).
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include "frame_ring.h"
#include "playback_controller.h"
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

// Drain everything currently in the ring through the sink core.
void drain(PlaybackSinkCore& core, std::uint64_t& emitted) {
  PlaybackSinkCore::ConsumedFrame out{};
  emitted = 0;
  while (core.next_output_frame(out) == PlaybackSinkCore::Outcome::Emitted) ++emitted;
}

}  // namespace

TEST(waterline_gate_holds_waterline_and_never_drops) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);

  std::atomic<bool> done{false};
  std::thread consumer([&] {
    PlaybackSinkCore::ConsumedFrame out{};
    std::uint64_t popped = 0;
    while (!done.load()) {
      if (core.next_output_frame(out) == PlaybackSinkCore::Outcome::Emitted) {
        ++popped;
        if (popped % 10 == 0) std::this_thread::sleep_for(1ms);
      } else {
        std::this_thread::sleep_for(1ms);
      }
    }
  });

  const auto frame = make_frame(7);
  std::uint64_t submitted = 0;
  while (submitted < 600) {
    const auto r = sub.submit_frame(frame.data(), frame.size(), 5ms);
    if (r == SubmitResult::Submitted) {
      ++submitted;
    } else if (r == SubmitResult::TimedOut) {
      // Producer is throttled; retrying is the contract (never dropping).
      continue;
    } else {
      throw std::runtime_error("unexpected submit outcome while streaming");
    }
  }
  done.store(true);
  consumer.join();

  // Everything submitted either drained already or is still staged.
  std::uint64_t emitted = 0;
  drain(core, emitted);
  CHECK(sub.peak_staged_frames() <= kPlaybackWaterlineFrames);
  CHECK_EQ(sub.ring_dropped(), 0ULL);  // drop-oldest branch never entered
  CHECK(sub.backpressure_events() > 0);  // the gate really engaged
  CHECK_EQ(sub.submitted_frames(), 600ULL);
  CHECK_EQ(core.discarded_stale_frames(), 0ULL);
  CHECK_EQ(core.output_frames(), 600ULL);
  CHECK_EQ(sub.submitted_samples(), core.output_samples());
  CHECK_EQ(st.ring.size(), 0ULL);
}

TEST(generation_filter_silences_stale_segment_after_switch) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);

  const auto seg_a = make_frame(1);
  for (int i = 0; i < 10; ++i) {
    CHECK_EQ(sub.submit_frame(seg_a.data(), seg_a.size(), 50ms), SubmitResult::Submitted);
  }
  // Segment switch to B: bump the driver generation (no explicit_stop).
  gen.store(2);
  const auto seg_b = make_frame(2);
  for (int i = 0; i < 5; ++i) {
    CHECK_EQ(sub.submit_frame(seg_b.data(), seg_b.size(), 50ms), SubmitResult::Submitted);
  }

  PlaybackSinkCore::ConsumedFrame out{};
  std::uint64_t emitted = 0;
  while (core.next_output_frame(out) == PlaybackSinkCore::Outcome::Emitted) {
    CHECK_EQ(out.header.generation, 2ULL);  // B-segment frames only
    CHECK_EQ(out.bytes[0], 2);              // A-segment payload never outputs
    ++emitted;
  }
  CHECK_EQ(emitted, 5ULL);
  CHECK_EQ(core.discarded_stale_frames(), 10ULL);
  CHECK_EQ(sub.ring_dropped(), 0ULL);

  const auto ledger = core.drain_ledger();
  CHECK_EQ(ledger.size(), 5ULL);
  for (std::size_t i = 0; i < ledger.size(); ++i) {
    CHECK_EQ(ledger[i].generation, 2ULL);
    CHECK(ledger[i].sequence >= i + 10);  // A-segment sequences precede B's
    CHECK_EQ(ledger[i].end_sample - ledger[i].start_sample, kFrameSamples);
  }
}

TEST(same_frame_replay_verdict_is_stable_and_idempotent) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{5};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  FrontierMonitor frontier;

  const auto frame = make_frame(9);
  // Replay of the same frame content under the active generation must be
  // judged identically each time (emitted), with monotonic frontiers.
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  frontier.sample(sub.submitted_samples(), core.output_samples());
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  frontier.sample(sub.submitted_samples(), core.output_samples());
  PlaybackSinkCore::ConsumedFrame out1{};
  PlaybackSinkCore::ConsumedFrame out2{};
  CHECK_EQ(core.next_output_frame(out1), PlaybackSinkCore::Outcome::Emitted);
  CHECK_EQ(core.next_output_frame(out2), PlaybackSinkCore::Outcome::Emitted);
  CHECK_EQ(std::memcmp(out1.bytes.data(), out2.bytes.data(), out1.len), 0);
  CHECK(out2.header.sequence > out1.header.sequence);

  // Two further identical replays queued under the still-active generation,
  // then a switch supersedes them: both are judged stale identically, while a
  // post-switch replay of the same content is judged emit again.
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  gen.store(6);
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  CHECK_EQ(core.next_output_frame(out1), PlaybackSinkCore::Outcome::Emitted);
  CHECK_EQ(out1.header.generation, 6ULL);
  CHECK_EQ(core.discarded_stale_frames(), 2ULL);
  CHECK_EQ(core.output_frames(), 3ULL);

  frontier.sample(sub.submitted_samples(), core.output_samples());
  CHECK_EQ(frontier.violations(), 0ULL);
  CHECK_EQ(sub.ring_dropped(), 0ULL);
}

TEST(empty_ring_starves_and_zero_fill_counts_underruns) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);

  PlaybackSinkCore::ConsumedFrame out{};
  CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Starved);
  CHECK_EQ(core.output_frames(), 0ULL);
  CHECK_EQ(core.underrun_frames(), 0ULL);  // starvation alone is not zero-fill

  // Stream-start queue fill books through its own counter, not underruns.
  core.record_startup_zero(kFramePayloadBytes);       // one full 10 ms frame
  core.record_startup_zero(kFramePayloadBytes / 2);   // partial -> rounds up
  core.record_startup_zero(0);                        // no-op
  CHECK_EQ(core.underrun_frames(), 0ULL);
  CHECK_EQ(core.startup_zero_frames(), 2ULL);

  const auto frame = make_frame(3);
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Emitted);
  CHECK_EQ(core.underrun_frames(), 0ULL);  // emission does not book underruns

  // Mid-stream, after playback has really started, zero-fills are underruns.
  core.record_underrun(kFramePayloadBytes);
  CHECK_EQ(core.underrun_frames(), 1ULL);
  CHECK_EQ(core.startup_zero_frames(), 2ULL);

  // After end-of-stream the zero-fill is stream-end padding, not an underrun.
  core.set_end_of_stream();
  core.record_underrun(kFramePayloadBytes * 3);
  CHECK_EQ(core.underrun_frames(), 1ULL);
  CHECK_EQ(core.tail_zero_frames(), 3ULL);
  CHECK(core.end_of_stream());

  CHECK_EQ(sub.invalid_submits(), 0ULL);
  CHECK_EQ(sub.submit_frame(nullptr, kFramePayloadBytes, 50ms), SubmitResult::Invalid);
  CHECK_EQ(sub.submit_frame(frame.data(), 4, 50ms), SubmitResult::Submitted);  // 1 sample-pair
  CHECK_EQ(sub.submit_frame(frame.data(), 3, 50ms), SubmitResult::Invalid);    // odd payload
  CHECK_EQ(sub.invalid_submits(), 2ULL);
}

TEST(explicit_stop_is_terminal_for_submitter_but_staged_frames_drain) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  FrontierMonitor frontier;

  const auto frame = make_frame(4);
  for (int i = 0; i < 5; ++i) {
    CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  }
  frontier.sample(sub.submitted_samples(), core.output_samples());

  CHECK(ctl.explicit_stop());
  CHECK_EQ(ctl.stop_requests(), 1ULL);
  CHECK_EQ(ctl.stop_transitions(), 1ULL);
  // Terminal: every later submit is refused, no new frames enter staging.
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Stopped);
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 0ms), SubmitResult::Stopped);
  CHECK_EQ(sub.submitted_frames(), 5ULL);

  // Stop Accepted != Physical Silence: staged frames still drain (recorded
  // honestly as post-stop output by the harness ledger).
  std::uint64_t emitted = 0;
  drain(core, emitted);
  CHECK_EQ(emitted, 5ULL);
  frontier.sample(sub.submitted_samples(), core.output_samples());
  CHECK_EQ(frontier.violations(), 0ULL);

  // Idempotent stop, transitions counted once (P3 semantics, unchanged).
  CHECK(ctl.explicit_stop());
  CHECK_EQ(ctl.stop_requests(), 2ULL);
  CHECK_EQ(ctl.stop_transitions(), 1ULL);
  CHECK_EQ(sub.ring_dropped(), 0ULL);
}

TEST(stop_signal_wakes_blocked_submitter_without_deadlock) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);

  const auto frame = make_frame(6);
  std::uint64_t submitted = 0;
  while (st.ring.size() < kPlaybackWaterlineFrames) {
    CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 1s), SubmitResult::Submitted);
    ++submitted;
  }
  CHECK_EQ(submitted, kPlaybackWaterlineFrames);

  SubmitResult blocked_result = SubmitResult::Submitted;
  std::thread producer([&] {
    blocked_result = sub.submit_frame(frame.data(), frame.size(), 30s);
  });
  std::this_thread::sleep_for(20ms);  // producer is parked at the waterline
  const auto t0 = std::chrono::steady_clock::now();
  sub.signal_stop();
  producer.join();
  const auto elapsed = std::chrono::steady_clock::now() - t0;

  CHECK_EQ(blocked_result, SubmitResult::Stopped);
  CHECK(elapsed < 2s);  // woke on the signal, not the 30 s timeout
  CHECK_EQ(sub.submitted_frames(), kPlaybackWaterlineFrames);
  CHECK_EQ(sub.ring_dropped(), 0ULL);
  CHECK(sub.stop_requested());

  // Draining releases the waterline; a fresh session may resume after clear.
  sub.clear_stop();
  std::uint64_t emitted = 0;
  drain(core, emitted);
  CHECK_EQ(emitted, kPlaybackWaterlineFrames);
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
}

TEST(waterline_timeout_rejects_without_touching_the_ring) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);

  const auto frame = make_frame(8);
  while (st.ring.size() < kPlaybackWaterlineFrames) {
    CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 1s), SubmitResult::Submitted);
  }
  const auto staged_before = st.ring.size();
  const auto submitted_before = sub.submitted_frames();

  const auto t0 = std::chrono::steady_clock::now();
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 60ms), SubmitResult::TimedOut);
  const auto elapsed = std::chrono::steady_clock::now() - t0;
  CHECK(elapsed >= 50ms);  // actually honoured the wait budget
  CHECK(elapsed < 2s);
  CHECK_EQ(st.ring.size(), staged_before);       // frame was not pushed
  CHECK_EQ(sub.submitted_frames(), submitted_before);
  CHECK_EQ(sub.wait_timeouts(), 1ULL);
  CHECK_EQ(sub.ring_dropped(), 0ULL);

  // One frame of room frees the gate again.
  PlaybackSinkCore::ConsumedFrame out{};
  CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Emitted);
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 60ms), SubmitResult::Submitted);
}

TEST(submitter_fills_generation_and_sample_cursor_headers) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);

  const auto frame = make_frame(2);
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  gen.store(2);
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);

  FrameHeader h{};
  std::uint8_t payload[kMaxPayloadBytes];
  std::size_t len = 0;
  std::uint64_t expected_start = 0;
  for (int i = 0; i < 3; ++i) {
    CHECK(st.ring.pop(h, payload, sizeof(payload), len));
    CHECK_EQ(len, kFramePayloadBytes);
    CHECK_EQ(h.payload_bytes, static_cast<std::uint32_t>(kFramePayloadBytes));
    CHECK_EQ(h.sequence, static_cast<std::uint64_t>(i));
    CHECK_EQ(h.sample_rate, static_cast<std::uint32_t>(kSampleRate));
    CHECK_EQ(h.channels, static_cast<std::uint16_t>(kChannels));
    CHECK(h.format == AudioFormat::S16LE);
    CHECK_EQ(h.start_sample, expected_start);
    CHECK_EQ(h.end_sample, expected_start + kFrameSamples);
    CHECK(h.monotonic_timestamp_ns > 0);
    expected_start += kFrameSamples;
    if (i == 0) CHECK(h.discontinuity);  // first frame of the stream
    if (i == 1) CHECK(!h.discontinuity);
    if (i == 2) {
      CHECK_EQ(h.generation, 2ULL);
      CHECK(h.discontinuity);  // first frame after the generation bump
    } else {
      CHECK_EQ(h.generation, 1ULL);
    }
  }
  CHECK_EQ(sub.submitted_samples(), 3 * kFrameSamples);
}

TEST(frontier_monitor_flags_overrun_and_regression) {
  FrontierMonitor ok;
  ok.sample(100, 90);
  ok.sample(120, 100);  // healthy: consumed <= submitted, both advancing
  CHECK_EQ(ok.violations(), 0ULL);

  FrontierMonitor submitted_regress;
  submitted_regress.sample(10, 5);
  submitted_regress.sample(8, 6);  // submitted regressed -> violation
  CHECK_EQ(submitted_regress.violations(), 1ULL);

  FrontierMonitor consumed_over;
  consumed_over.sample(10, 5);
  consumed_over.sample(10, 12);  // consumed > submitted -> violation
  CHECK_EQ(consumed_over.violations(), 1ULL);

  FrontierMonitor consumed_regress;
  consumed_regress.sample(10, 5);
  consumed_regress.sample(12, 4);  // consumed regressed -> violation
  CHECK_EQ(consumed_regress.violations(), 1ULL);
}

TEST(driver_constants_match_p3_playback_geometry) {
  CHECK_EQ(kPlaybackWaterlineFrames, static_cast<std::size_t>(200));
  CHECK_EQ(kPlaybackRingFrames, static_cast<std::size_t>(256));
  CHECK(kPlaybackWaterlineFrames < kPlaybackRingFrames);
  CHECK_EQ(kFramePayloadBytes, static_cast<std::size_t>(1920));
  CHECK_EQ(kFrameSamples, static_cast<std::size_t>(480));
}

int main() { return diis::test::run_all(); }
