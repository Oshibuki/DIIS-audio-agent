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

#include "frame_ring.h"
#include "frame_ring_region.h"
#include "playback_controller.h"
#include "playback_driver.h"
#include "test_framework.h"

using namespace diis::audio;
using namespace std::chrono_literals;

namespace {

struct Staging {
  FrameRingRegion region;
  FrameRing ring;
  Staging() : region(kPlaybackRingFrames), ring(region.data(), kPlaybackRingFrames) {}
};

std::array<std::uint8_t, kFramePayloadBytes> make_frame(std::uint8_t marker) {
  std::array<std::uint8_t, kFramePayloadBytes> frame{};
  frame[0] = marker;
  return frame;
}

std::uint64_t now_ns() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

// Emulate one PipeWirePlaybackSink write: pop a current-generation frame and
// book it as written to the device at `written_ns` (the sink stamps its
// steady clock when the frame's last byte lands in the buffer).
bool emit_one(PlaybackSinkCore& core, PlaybackSinkCore::ConsumedFrame& out,
              std::uint64_t written_ns) {
  if (core.next_output_frame(out) != PlaybackSinkCore::Outcome::Emitted) return false;
  core.mark_written(out, written_ns);
  return true;
}

bool emit_one(PlaybackSinkCore& core, PlaybackSinkCore::ConsumedFrame& out) {
  return emit_one(core, out, now_ns());
}

// Drain everything currently in the ring through the sink core.
void drain(PlaybackSinkCore& core, std::uint64_t& emitted) {
  PlaybackSinkCore::ConsumedFrame out{};
  emitted = 0;
  while (emit_one(core, out)) ++emitted;
}

}  // namespace

TEST(staging_storage_aligns_control_and_slots) {
  Staging st;
  const auto base = reinterpret_cast<std::uintptr_t>(st.region.data());
  CHECK_EQ(base % alignof(RingControl), 0u);
  CHECK_EQ((base + sizeof(RingControl)) % alignof(FrameSlot), 0u);
}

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
      if (emit_one(core, out)) {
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
  while (emit_one(core, out)) {
    CHECK_EQ(out.header.generation, 2ULL);  // B-segment frames only
    CHECK_EQ(out.bytes[0], 2);              // A-segment payload never outputs
    ++emitted;
  }
  CHECK_EQ(emitted, 5ULL);
  CHECK_EQ(core.discarded_stale_frames(), 10ULL);
  CHECK_EQ(sub.ring_dropped(), 0ULL);

  const auto ledger = core.drain_ledger();
  CHECK_EQ(ledger.size(), 5ULL);
  std::uint64_t expected_start = 0;
  for (std::size_t i = 0; i < ledger.size(); ++i) {
    CHECK_EQ(ledger[i].generation, 2ULL);
    CHECK(ledger[i].sequence >= i + 10);  // A-segment sequences precede B's
    CHECK_EQ(ledger[i].end_sample - ledger[i].start_sample, kFrameSamples);
    // Write-cursor geometry: only written frames occupy device positions,
    // so the ten discarded A frames leave no gap in the ledger ranges.
    CHECK_EQ(ledger[i].start_sample, expected_start);
    CHECK(ledger[i].written_ns > 0);
    CHECK(i == 0 || ledger[i].written_ns >= ledger[i - 1].written_ns);
    expected_start = ledger[i].end_sample;
  }
  CHECK_EQ(expected_start, 5 * kFrameSamples);
  CHECK_EQ(core.output_frames(), 5ULL);
  CHECK_EQ(core.output_samples(), 5 * kFrameSamples);
}

TEST(write_clock_ledger_books_only_written_frames_verbatim) {
  // P0-1 (issue #65 fix round): the ledger must record the caller's write
  // clock verbatim, skip frames that never reach the device, and keep the
  // write cursor dense. A stale frame popped after the generation bump may
  // not occupy device positions, while a row booked with a clock that
  // interleaves generations must survive untouched — that ordering is what
  // tts-e4-007-stats.py measures for overlap, so it cannot be smoothed away
  // here.
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);

  const auto fa = make_frame(1), fb = make_frame(2);
  for (int i = 0; i < 4; ++i) {
    CHECK_EQ(sub.submit_frame(fa.data(), fa.size(), 50ms), SubmitResult::Submitted);
  }
  PlaybackSinkCore::ConsumedFrame out{};
  CHECK(emit_one(core, out, 1000));  // A0 written
  CHECK(emit_one(core, out, 2000));  // A1 written
  gen.store(2);                       // switch: A2/A3 in the ring go stale
  for (int i = 0; i < 2; ++i) {
    CHECK_EQ(sub.submit_frame(fb.data(), fb.size(), 50ms), SubmitResult::Submitted);
  }
  CHECK(emit_one(core, out, 3000));   // pops discard A2+A3, emit B0
  // Split-frame accounting: when the caller's pending buffer shrinks during
  // a multi-cycle write, the row still books the FULL pop-time payload length
  // (header.payload_bytes), not the final segment.
  CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Emitted);  // B1
  out.len = kFramePayloadBytes / 2;
  core.mark_written(out, 2500);
  CHECK_EQ(core.output_frames(), 4ULL);
  CHECK_EQ(core.output_samples(), 4 * kFrameSamples);

  CHECK_EQ(core.discarded_stale_frames(), 2ULL);
  CHECK_EQ(sub.ring_dropped(), 0ULL);

  const auto ledger = core.drain_ledger();
  CHECK_EQ(ledger.size(), 4ULL);
  CHECK_EQ(ledger[0].generation, 1ULL);
  CHECK_EQ(ledger[1].generation, 1ULL);
  CHECK_EQ(ledger[2].generation, 2ULL);
  CHECK_EQ(ledger[3].generation, 2ULL);
  // Write-out clocks recorded verbatim (2500 after 3000: honest pass-through).
  CHECK_EQ(ledger[0].written_ns, 1000ULL);
  CHECK_EQ(ledger[1].written_ns, 2000ULL);
  CHECK_EQ(ledger[2].written_ns, 3000ULL);
  CHECK_EQ(ledger[3].written_ns, 2500ULL);
  // Submit-side stamps still carried for cross-checking (distinct from the
  // write clock, monotonic in submit order).
  for (std::size_t i = 0; i < ledger.size(); ++i) {
    CHECK(ledger[i].timestamp_ns > 0);
    CHECK(i == 0 || ledger[i].timestamp_ns >= ledger[i - 1].timestamp_ns);
  }
  // Dense device write cursor: 480-sample runs starting at 0, no gap for the
  // two frames discarded at pop time.
  std::uint64_t expected_start = 0;
  for (const auto& row : ledger) {
    CHECK_EQ(row.start_sample, expected_start);
    CHECK_EQ(row.end_sample, expected_start + kFrameSamples);
    CHECK_EQ(row.bytes, kFramePayloadBytes);
    expected_start += kFrameSamples;
  }
  CHECK_EQ(expected_start, 4 * kFrameSamples);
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
  CHECK(emit_one(core, out1));
  CHECK(emit_one(core, out2));
  CHECK_EQ(std::memcmp(out1.bytes.data(), out2.bytes.data(), out1.len), 0);
  CHECK(out2.header.sequence > out1.header.sequence);

  // Two further identical replays queued under the still-active generation,
  // then a switch supersedes them: both are judged stale identically, while a
  // post-switch replay of the same content is judged emit again.
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  gen.store(6);
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  CHECK(emit_one(core, out1));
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

  // The stop signal is terminal for this submitter instance: draining
  // releases the waterline but a blocked submitter never resumes (a fresh
  // session constructs a fresh submitter over the same ring).
  CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Stopped);
  std::uint64_t emitted = 0;
  drain(core, emitted);
  CHECK_EQ(emitted, kPlaybackWaterlineFrames);
  BackpressureSubmitter sub2(ctl, st.ring, gen);
  CHECK_EQ(sub2.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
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

  // One frame of room frees the gate again (pop alone frees the ring slot).
  PlaybackSinkCore::ConsumedFrame out{};
  CHECK(emit_one(core, out));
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
