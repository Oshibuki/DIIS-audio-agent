// Issue #74 (P6-V5) CI unit tests — PipeWire-free sink fast-drain cutoff mode:
// stop-triggered ring abandonment (discarded_unwritten), zero-fill drain
// classification independent of startup/underrun/EOS-tail buckets, exact
// submitted = written + stale + unwritten identity, generation-filter
// compatibility, default-mode preservation and a synthetic-clock silence
// latency bound (E3 model, not an E4 physical measurement).
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <vector>

#include "frame_ring.h"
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

std::uint64_t now_ns() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

bool emit_one(PlaybackSinkCore& core, PlaybackSinkCore::ConsumedFrame& out,
              std::uint64_t written_ns) {
  if (core.next_output_frame(out) != PlaybackSinkCore::Outcome::Emitted) return false;
  core.mark_written(out, written_ns);
  return true;
}

void drain(PlaybackSinkCore& core, std::uint64_t& emitted) {
  PlaybackSinkCore::ConsumedFrame out{};
  emitted = 0;
  while (emit_one(core, out, now_ns())) ++emitted;
}

constexpr std::uint64_t kDefaultQuantumSamples = 1024;
constexpr std::uint64_t kDefaultQuantumNs =
    kDefaultQuantumSamples * 1'000'000'000ULL / kSampleRate;
constexpr std::size_t kDefaultQuantumBytes =
    kDefaultQuantumSamples * kChannels * kBytesPerSample;
static_assert(kDefaultQuantumNs == 21333333ULL);
static_assert(kDefaultQuantumBytes == 4096);

}  // namespace

TEST(cutoff_discards_unwritten_frames_and_identity_is_exact) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  PlaybackDrainGate gate(ctl, core);

  const auto frame = make_frame(5);
  for (int i = 0; i < 20; ++i) {
    CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  }
  PlaybackSinkCore::ConsumedFrame out{};
  for (int i = 0; i < 4; ++i) {
    CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Emitted);
    core.mark_written(out, 1'000'000ULL + static_cast<std::uint64_t>(i) * 10'000'000ULL);
  }

  // A cutoff cannot be armed while the session is still Running.
  CHECK(!gate.trigger(5'000'000));
  CHECK(!core.cutoff_requested());
  CHECK(!core.cutoff_active());

  CHECK(ctl.explicit_stop());
  CHECK(gate.trigger(5'000'000));
  CHECK_EQ(gate.accepted_ns(), 5'000'000ULL);
  CHECK(!gate.trigger(99'000'000));  // idempotent: keeps the first accepted_ns
  CHECK_EQ(gate.accepted_ns(), 5'000'000ULL);
  CHECK(core.cutoff_requested());
  CHECK_EQ(st.ring.size(), 16ULL);  // resident frames are discarded at drain start

  // The sink's process cycle after stop fills the full device buffer with
  // silence instead of pulling frames from the ring.
  std::array<std::uint8_t, kDefaultQuantumBytes> buf;
  buf.fill(0xAB);
  CHECK(gate.drain_cycle(buf.data(), buf.size(), kDefaultQuantumNs));
  for (auto b : buf) CHECK_EQ(b, static_cast<std::uint8_t>(0));
  CHECK(gate.drain_complete());
  CHECK_EQ(core.drain_complete_ns(), kDefaultQuantumNs);

  CHECK_EQ(core.discarded_unwritten(), 16ULL);
  CHECK_EQ(core.discarded_stale_frames(), 0ULL);
  CHECK_EQ(core.output_frames(), 4ULL);
  CHECK_EQ(core.output_samples(), 4 * kFrameSamples);
  const auto ledger = core.drain_ledger();
  CHECK_EQ(ledger.size(), 4ULL);
  for (std::size_t i = 0; i < ledger.size(); ++i) {
    CHECK_EQ(ledger[i].sequence, static_cast<std::uint64_t>(i));
    CHECK_EQ(ledger[i].generation, 1ULL);
  }
  CHECK_EQ(sub.submitted_frames(), 20ULL);
  CHECK_EQ(st.ring.size(), 0ULL);
  CHECK_EQ(sub.ring_dropped(), 0ULL);
  CHECK_EQ(core.drain_zero_frames(),
           (kDefaultQuantumBytes + kFramePayloadBytes - 1) / kFramePayloadBytes);
  CHECK_EQ(core.underrun_frames(), 0ULL);
  CHECK_EQ(core.startup_zero_frames(), 0ULL);
  CHECK_EQ(core.tail_zero_frames(), 0ULL);

  // No further ring consumption or ledger rows after the cutoff.
  CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Starved);
  CHECK_EQ(core.output_frames(), 4ULL);
  CHECK_EQ(core.drain_ledger().size(), 0ULL);

  // A repeated drain cycle is idempotent and books no extra silence.
  std::array<std::uint8_t, kDefaultQuantumBytes> buf2;
  buf2.fill(0xCD);
  CHECK(gate.drain_cycle(buf2.data(), buf2.size(), kDefaultQuantumNs * 2));
  for (auto b : buf2) CHECK_EQ(b, static_cast<std::uint8_t>(0));
  CHECK_EQ(core.drain_zero_frames(),
           (kDefaultQuantumBytes + kFramePayloadBytes - 1) / kFramePayloadBytes);
  CHECK_EQ(core.drain_complete_ns(), kDefaultQuantumNs);
}

TEST(cutoff_zero_fill_keeps_eos_and_tail_zero_classification) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  PlaybackDrainGate gate(ctl, core);

  // Normal-mode classification baseline: stream-start fill, mid-stream
  // underrun, then post-EOS tail padding.
  core.record_startup_zero(kFramePayloadBytes);
  core.record_underrun(kFramePayloadBytes);
  core.set_end_of_stream();
  core.record_underrun(kFramePayloadBytes * 2);

  const auto frame = make_frame(8);
  for (int i = 0; i < 6; ++i) {
    CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  }
  PlaybackSinkCore::ConsumedFrame out{};
  for (int i = 0; i < 2; ++i) {
    CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Emitted);
    core.mark_written(out, 1'000'000ULL + static_cast<std::uint64_t>(i) * 10'000'000ULL);
  }
  CHECK(ctl.explicit_stop());
  CHECK(gate.trigger(1'000'000));

  std::array<std::uint8_t, kDefaultQuantumBytes> buf;
  buf.fill(0x5A);
  CHECK(gate.drain_cycle(buf.data(), buf.size(), kDefaultQuantumNs));
  for (auto b : buf) CHECK_EQ(b, static_cast<std::uint8_t>(0));

  // Cutoff silence lands in its own drain bucket, never mixed with the
  // pre-existing startup/underrun/EOS-tail buckets.
  CHECK_EQ(core.drain_zero_frames(),
           (kDefaultQuantumBytes + kFramePayloadBytes - 1) / kFramePayloadBytes);
  CHECK_EQ(core.startup_zero_frames(), 1ULL);
  CHECK_EQ(core.underrun_frames(), 1ULL);
  CHECK_EQ(core.tail_zero_frames(), 2ULL);
  CHECK(core.end_of_stream());
  CHECK_EQ(core.discarded_unwritten(), 4ULL);
  CHECK_EQ(core.output_frames(), 2ULL);
  const auto ledger = core.drain_ledger();
  CHECK_EQ(ledger.size(), 2ULL);
  for (const auto& row : ledger) CHECK_EQ(row.generation, 1ULL);
  CHECK_EQ(sub.submitted_frames(),
           core.output_frames() + core.discarded_stale_frames() + core.discarded_unwritten());
}

TEST(cutoff_composes_with_generation_filter) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  PlaybackDrainGate gate(ctl, core);

  const auto gen1 = make_frame(1);
  for (int i = 0; i < 6; ++i) {
    CHECK_EQ(sub.submit_frame(gen1.data(), gen1.size(), 50ms), SubmitResult::Submitted);
  }
  PlaybackSinkCore::ConsumedFrame out{};
  for (int i = 0; i < 2; ++i) {
    CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Emitted);
    core.mark_written(out, 1'000'000ULL + static_cast<std::uint64_t>(i) * 10'000'000ULL);
  }
  // Segment switch via generation only (no explicit_stop): four gen-1 frames
  // stay staged under the new generation, four gen-2 frames are queued after.
  gen.store(2);
  const auto gen2 = make_frame(2);
  for (int i = 0; i < 4; ++i) {
    CHECK_EQ(sub.submit_frame(gen2.data(), gen2.size(), 50ms), SubmitResult::Submitted);
  }
  // One normal sink cycle filters the stale gen-1 frames and writes one gen-2
  // frame before the session stop arrives.
  CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Emitted);
  CHECK_EQ(out.header.generation, 2ULL);
  CHECK_EQ(out.bytes[0], 2);
  core.mark_written(out, 25'000'000ULL);
  CHECK_EQ(core.discarded_stale_frames(), 4ULL);

  CHECK(ctl.explicit_stop());
  CHECK(gate.trigger(26'000'000));
  std::array<std::uint8_t, kDefaultQuantumBytes> buf;
  buf.fill(0xEE);
  CHECK(gate.drain_cycle(buf.data(), buf.size(), 42'666'666));
  for (auto b : buf) CHECK_EQ(b, static_cast<std::uint8_t>(0));

  // Three gen-2 frames were resident at stop: discarded as unwritten, never
  // emitted. Old-generation counting is not folded into discarded_unwritten.
  CHECK_EQ(core.discarded_unwritten(), 3ULL);
  CHECK_EQ(core.discarded_stale_frames(), 4ULL);
  CHECK_EQ(core.output_frames(), 3ULL);
  const auto ledger = core.drain_ledger();
  CHECK_EQ(ledger.size(), 3ULL);
  CHECK_EQ(ledger[0].generation, 1ULL);
  CHECK_EQ(ledger[1].generation, 1ULL);
  CHECK_EQ(ledger[2].generation, 2ULL);
  CHECK_EQ(ledger[2].sequence, 6ULL);
  CHECK_EQ(sub.submitted_frames(), 10ULL);
  CHECK_EQ(sub.submitted_frames(),
           core.output_frames() + core.discarded_stale_frames() + core.discarded_unwritten());
  CHECK_EQ(st.ring.size(), 0ULL);
  CHECK_EQ(sub.ring_dropped(), 0ULL);
}

TEST(cutoff_counts_pending_partial_frame_as_unwritten) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  PlaybackDrainGate gate(ctl, core);

  const auto frame = make_frame(3);
  for (int i = 0; i < 5; ++i) {
    CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
  }
  PlaybackSinkCore::ConsumedFrame out{};
  CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Emitted);
  core.mark_written(out, 1'000'000ULL);
  // Second frame is popped into the sink's pending buffer (a partial sub-frame
  // write) and is not yet booked as written when stop arrives.
  CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Emitted);

  CHECK(ctl.explicit_stop());
  CHECK(gate.trigger(2'000'000));
  core.record_discarded_unwritten(1);  // sink abandons its partial pending frame
  std::array<std::uint8_t, kDefaultQuantumBytes> buf;
  buf.fill(0x11);
  CHECK(gate.drain_cycle(buf.data(), buf.size(), kDefaultQuantumNs));
  for (auto b : buf) CHECK_EQ(b, static_cast<std::uint8_t>(0));

  CHECK_EQ(core.output_frames(), 1ULL);
  CHECK_EQ(core.discarded_unwritten(), 4ULL);  // 1 pending + 3 resident in ring
  CHECK_EQ(core.discarded_stale_frames(), 0ULL);
  const auto ledger = core.drain_ledger();
  CHECK_EQ(ledger.size(), 1ULL);
  CHECK_EQ(ledger[0].sequence, 0ULL);
  CHECK_EQ(sub.submitted_frames(),
           core.output_frames() + core.discarded_stale_frames() + core.discarded_unwritten());
  CHECK_EQ(st.ring.size(), 0ULL);
}

TEST(cutoff_disabled_or_untriggered_preserves_default_drain) {
  // (a) Default mode: explicit stop without cutoff still drains staged frames.
  {
    Staging st;
    PlaybackController ctl(st.ring);
    std::atomic<std::uint64_t> gen{1};
    BackpressureSubmitter sub(ctl, st.ring, gen);
    PlaybackSinkCore core(st.ring, gen);
    PlaybackDrainGate gate(ctl, core);

    const auto frame = make_frame(4);
    for (int i = 0; i < 5; ++i) {
      CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
    }
    CHECK(ctl.explicit_stop());
    std::uint64_t emitted = 0;
    drain(core, emitted);
    CHECK_EQ(emitted, 5ULL);
    CHECK(!core.cutoff_requested());
    CHECK(!core.cutoff_active());
    CHECK_EQ(core.discarded_unwritten(), 0ULL);
    CHECK_EQ(core.drain_zero_frames(), 0ULL);
    CHECK_EQ(core.drain_complete_ns(), 0ULL);
    CHECK_EQ(core.output_frames(), 5ULL);
    CHECK_EQ(sub.submitted_frames(),
             core.output_frames() + core.discarded_stale_frames() + core.discarded_unwritten());

    std::array<std::uint8_t, kDefaultQuantumBytes> buf;
    buf.fill(0x77);
    CHECK(!gate.drain_cycle(buf.data(), buf.size(), kDefaultQuantumNs));
    CHECK_EQ(buf[0], static_cast<std::uint8_t>(0x77));  // untouched in default mode
  }
  // (b) Configurable switch off: trigger is refused even after stop accepted.
  {
    Staging st;
    PlaybackController ctl(st.ring);
    std::atomic<std::uint64_t> gen{1};
    BackpressureSubmitter sub(ctl, st.ring, gen);
    PlaybackSinkCore core(st.ring, gen);
    PlaybackDrainGate gate(ctl, core, PlaybackDrainGateConfig{.enabled = false});

    const auto frame = make_frame(6);
    for (int i = 0; i < 5; ++i) {
      CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
    }
    CHECK(ctl.explicit_stop());
    CHECK(!gate.trigger(1'000'000));
    CHECK(!gate.triggered());
    CHECK(!core.cutoff_requested());
    std::uint64_t emitted = 0;
    drain(core, emitted);
    CHECK_EQ(emitted, 5ULL);
    CHECK_EQ(core.discarded_unwritten(), 0ULL);
    CHECK_EQ(core.drain_zero_frames(), 0ULL);
    CHECK_EQ(core.output_frames(), 5ULL);
  }
}

TEST(cutoff_gate_device_quantum_is_configurable) {
  // A smaller configured quantum (one 480-sample 10 ms frame = 1920 bytes)
  // completes the drain in one cycle; the default 1024-sample quantum needs
  // the full 4096-byte buffer before the drain is considered complete.
  {
    Staging st;
    PlaybackController ctl(st.ring);
    std::atomic<std::uint64_t> gen{1};
    BackpressureSubmitter sub(ctl, st.ring, gen);
    PlaybackSinkCore core(st.ring, gen);
    PlaybackDrainGate gate(
        ctl, core,
        PlaybackDrainGateConfig{.enabled = true, .device_quantum_samples = kFrameSamples});
    const auto frame = make_frame(7);
    for (int i = 0; i < 3; ++i) {
      CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
    }
    CHECK(ctl.explicit_stop());
    CHECK(gate.trigger(1'000));
    std::array<std::uint8_t, kFramePayloadBytes> buf;
    buf.fill(0x22);
    CHECK(gate.drain_cycle(buf.data(), buf.size(), 10'000'000));
    for (auto b : buf) CHECK_EQ(b, static_cast<std::uint8_t>(0));
    CHECK_EQ(core.discarded_unwritten(), 3ULL);
    CHECK_EQ(core.drain_zero_frames(), 1ULL);
    CHECK_EQ(core.drain_complete_ns(), 10'000'000ULL);
  }
  {
    Staging st;
    PlaybackController ctl(st.ring);
    std::atomic<std::uint64_t> gen{1};
    BackpressureSubmitter sub(ctl, st.ring, gen);
    PlaybackSinkCore core(st.ring, gen);
    PlaybackDrainGate gate(ctl, core);
    const auto frame = make_frame(8);
    CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
    CHECK(ctl.explicit_stop());
    CHECK(gate.trigger(1'000));
    std::array<std::uint8_t, kDefaultQuantumBytes> buf;
    buf.fill(0x33);
    // A partial 1920-byte fill is shorter than the 4096-byte device quantum:
    // not drained yet, so the gate keeps requesting silence.
    CHECK(!gate.drain_cycle(buf.data(), kFramePayloadBytes, 5'000'000));
    CHECK(!gate.drain_complete());
    CHECK_EQ(core.drain_complete_ns(), 0ULL);
    CHECK(gate.drain_cycle(buf.data(), kDefaultQuantumBytes - kFramePayloadBytes,
                           10'000'000));
    CHECK(gate.drain_complete());
    CHECK_EQ(core.drain_complete_ns(), 10'000'000ULL);
    CHECK_EQ(core.drain_zero_frames(),
             (kDefaultQuantumBytes + kFramePayloadBytes - 1) / kFramePayloadBytes);
  }
}

TEST(synthetic_clock_cutoff_silence_latency_within_device_quantum) {
  // E3 synthetic-clock model only (NOT an E4 physical-silence measurement):
  // the device requests one 1024-sample buffer per 21,333,333 ns cycle at
  // 48 kHz. Stop is accepted at several offsets inside the in-flight quantum;
  // the next process cycle must zero-fill the buffer and complete the drain,
  // so modeled silence latency stays <= one device quantum.
  constexpr std::uint64_t kCycleBoundary = 1'000'000'000ULL;
  const std::uint64_t offsets_ns[] = {0, 1'000'000, 5'000'000, 10'000'000, 20'000'000};
  for (const auto offset_ns : offsets_ns) {
    Staging st;
    PlaybackController ctl(st.ring);
    std::atomic<std::uint64_t> gen{1};
    BackpressureSubmitter sub(ctl, st.ring, gen);
    PlaybackSinkCore core(st.ring, gen);
    PlaybackDrainGate gate(ctl, core);

    const auto frame = make_frame(9);
    for (int i = 0; i < 10; ++i) {
      CHECK_EQ(sub.submit_frame(frame.data(), frame.size(), 50ms), SubmitResult::Submitted);
    }
    PlaybackSinkCore::ConsumedFrame out{};
    for (int i = 0; i < 2; ++i) {
      CHECK_EQ(core.next_output_frame(out), PlaybackSinkCore::Outcome::Emitted);
      core.mark_written(out, kCycleBoundary + static_cast<std::uint64_t>(i) * 10'000'000ULL);
    }

    const std::uint64_t accepted_ns = kCycleBoundary + offset_ns;
    CHECK(ctl.explicit_stop());
    CHECK(gate.trigger(accepted_ns));

    // Device asks for its next buffer one quantum after the in-flight cycle.
    const std::uint64_t next_process_ns = kCycleBoundary + kDefaultQuantumNs;
    std::array<std::uint8_t, kDefaultQuantumBytes> buf;
    buf.fill(0xCC);
    CHECK(gate.drain_cycle(buf.data(), buf.size(), next_process_ns));
    for (auto b : buf) CHECK_EQ(b, static_cast<std::uint8_t>(0));
    CHECK(gate.drain_complete());

    const std::uint64_t silence_latency_ns = core.drain_complete_ns() - accepted_ns;
    CHECK(silence_latency_ns <= kDefaultQuantumNs);
    CHECK_EQ(core.drain_zero_frames(),
             (kDefaultQuantumBytes + kFramePayloadBytes - 1) / kFramePayloadBytes);
    CHECK_EQ(core.output_frames(), 2ULL);  // no ledger row after the cutoff
    CHECK_EQ(core.discarded_unwritten(), 8ULL);
    CHECK_EQ(sub.submitted_frames(),
             core.output_frames() + core.discarded_stale_frames() + core.discarded_unwritten());

    // Already-drained cycles never book more silence.
    std::array<std::uint8_t, kDefaultQuantumBytes> again;
    again.fill(0xDD);
    CHECK(gate.drain_cycle(again.data(), again.size(), next_process_ns + kDefaultQuantumNs));
    for (auto b : again) CHECK_EQ(b, static_cast<std::uint8_t>(0));
    CHECK_EQ(core.drain_zero_frames(),
             (kDefaultQuantumBytes + kFramePayloadBytes - 1) / kFramePayloadBytes);
    CHECK_EQ(core.drain_complete_ns(), next_process_ns);
  }
}

int main() { return diis::test::run_all(); }
