// Issue #71 (P6-V2) CI unit tests — PipeWire-free reference signal chain:
// - reference tee samples PCM at the device-write instant (mark_written) and
//   carries the exact ledger row metadata (generation/start_sample/
//   end_sample/written_ns), sample-aligned with the output ledger;
// - tee disabled/absent leaves the write-out path uncopied (zero-copy);
// - reference_generation advances with playback_generation and old-generation
//   reference frames/evidence are invalidated after a switch;
// - Reference Gap rises on a write-out dropout and clears when writes resume,
//   with parameterised thresholds and documented defaults.
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <vector>

#include "aec_reference_gap.h"
#include "aec_reference_tap.h"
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

// Deterministic per-frame payload: every byte is tagged by frame index so any
// byte shift/truncation in the tee is visible.
std::array<std::uint8_t, kFramePayloadBytes> make_frame(std::uint8_t tag) {
  std::array<std::uint8_t, kFramePayloadBytes> frame{};
  for (std::size_t i = 0; i < frame.size(); ++i) {
    frame[i] = static_cast<std::uint8_t>((tag * 31u + i) & 0xffu);
  }
  return frame;
}

bool submit_one(BackpressureSubmitter& sub,
                const std::array<std::uint8_t, kFramePayloadBytes>& pcm) {
  return sub.submit_frame(pcm.data(), pcm.size(), 5ms) == SubmitResult::Submitted;
}

bool write_one(PlaybackSinkCore& core, std::uint64_t written_ns) {
  PlaybackSinkCore::ConsumedFrame frame{};
  if (core.next_output_frame(frame) != PlaybackSinkCore::Outcome::Emitted) return false;
  core.mark_written(frame, written_ns);
  return true;
}

FrameHeader capture_header(std::uint64_t generation, std::uint64_t ts_ns) {
  FrameHeader h{};
  h.generation = generation;
  h.monotonic_timestamp_ns = ts_ns;
  h.sample_rate = static_cast<std::uint32_t>(kSampleRate);
  h.channels = static_cast<std::uint16_t>(kChannels);
  h.format = AudioFormat::S16LE;
  h.payload_bytes = static_cast<std::uint32_t>(kFramePayloadBytes);
  return h;
}

}  // namespace

TEST(reference_tap_copies_pcm_and_ledger_metadata_sample_aligned_at_write_instant) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);

  {
    AecReferenceTap tap(gen, AecReferenceTapConfig{.enabled = true});
    tap.attach(core);
    CHECK(core.has_write_observer());

    constexpr std::size_t kFrames = 5;
    std::vector<std::array<std::uint8_t, kFramePayloadBytes>> sent;
    sent.reserve(kFrames);
    for (std::size_t i = 0; i < kFrames; ++i) {
      auto frame = make_frame(static_cast<std::uint8_t>(i + 1));
      CHECK(submit_one(sub, frame));
      sent.push_back(frame);
    }
    constexpr std::uint64_t kBaseNs = 1'000'000'000ULL;
    constexpr std::uint64_t kStepNs = 10'000'000ULL;
    for (std::size_t i = 0; i < kFrames; ++i) {
      CHECK(write_one(core, kBaseNs + i * kStepNs));
    }

    ReferenceFrame ref{};
    for (std::size_t i = 0; i < kFrames; ++i) {
      CHECK(tap.pop(ref));
      CHECK_EQ(ref.header.generation, 1ULL);
      CHECK_EQ(ref.header.sequence, static_cast<std::uint64_t>(i));
      // Write-cursor sample range from the ledger row: consecutive, 480
      // samples per 10 ms frame, exactly sample-aligned with the output.
      CHECK_EQ(ref.header.start_sample, static_cast<std::uint64_t>(i) * kFrameSamples);
      CHECK_EQ(ref.header.end_sample, static_cast<std::uint64_t>(i + 1) * kFrameSamples);
      CHECK_EQ(ref.header.end_sample - ref.header.start_sample, kFrameSamples);
      CHECK_EQ(ref.written_ns, kBaseNs + i * kStepNs);
      CHECK_EQ(ref.header.payload_bytes, static_cast<std::uint32_t>(kFramePayloadBytes));
      CHECK_EQ(ref.header.sample_rate, static_cast<std::uint32_t>(kSampleRate));
      CHECK_EQ(ref.header.channels, static_cast<std::uint16_t>(kChannels));
      CHECK(ref.header.format == AudioFormat::S16LE);
      CHECK(std::memcmp(ref.pcm.data(), sent[i].data(), kFramePayloadBytes) == 0);
    }
    CHECK(!tap.pop(ref));
    CHECK_EQ(tap.copied_frames(), static_cast<std::uint64_t>(kFrames));
    CHECK_EQ(tap.stale_writeout_frames(), 0ULL);
    CHECK_EQ(tap.invalidated_frames(), 0ULL);

    // Parameter names reflect the ledger-row metadata contract.
    const auto ledger = core.drain_ledger();
    CHECK_EQ(ledger.size(), kFrames);
    for (std::size_t i = 0; i < ledger.size(); ++i) {
      CHECK_EQ(ledger[i].generation, 1ULL);
      CHECK_EQ(ledger[i].start_sample, static_cast<std::uint64_t>(i) * kFrameSamples);
      CHECK_EQ(ledger[i].end_sample, static_cast<std::uint64_t>(i + 1) * kFrameSamples);
      CHECK_EQ(ledger[i].written_ns, kBaseNs + i * kStepNs);
    }
  }
  // The tap detaches its observer on destruction: no dangling callback.
  CHECK(!core.has_write_observer());
}

TEST(reference_tap_delivers_full_pcm_after_sink_splits_a_frame_across_buffers) {
  // PipeWirePlaybackSink::fill_from_core advances `pending` across quantum
  // buffers (1024 B is not a multiple of 1920 B): it memmoves the tail to the
  // front and shrinks `pending.len` before mark_written is called. The tee
  // must still deliver the full original frame, not the shifted remainder.
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  AecReferenceTap tap(gen, AecReferenceTapConfig{.enabled = true});
  tap.attach(core);

  const auto sent = make_frame(42);
  CHECK(submit_one(sub, sent));

  PlaybackSinkCore::ConsumedFrame pending{};
  CHECK(core.next_output_frame(pending) == PlaybackSinkCore::Outcome::Emitted);
  constexpr std::size_t kFirstTake = 1024;
  static_assert(kFirstTake < kFramePayloadBytes);
  std::memmove(pending.bytes.data(), pending.bytes.data() + kFirstTake,
               kFramePayloadBytes - kFirstTake);
  pending.len = kFramePayloadBytes - kFirstTake;

  core.mark_written(pending, 123'456'789ULL);

  ReferenceFrame ref{};
  CHECK(tap.pop(ref));
  CHECK_EQ(ref.header.payload_bytes, static_cast<std::uint32_t>(kFramePayloadBytes));
  CHECK_EQ(ref.written_ns, 123'456'789ULL);
  CHECK(std::memcmp(ref.pcm.data(), sent.data(), kFramePayloadBytes) == 0);
}

TEST(reference_tap_disabled_keeps_write_path_uncopied_and_switch_is_configurable) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);

  AecReferenceTap tap(gen, AecReferenceTapConfig{.enabled = false});
  tap.attach(core);
  // Tee off: no observer installed, so PlaybackSinkCore runs the existing
  // zero-copy write path (no PCM snapshot, no callback, no copy).
  CHECK(!tap.enabled());
  CHECK(!core.has_write_observer());

  const auto f1 = make_frame(1);
  const auto f2 = make_frame(2);
  CHECK(submit_one(sub, f1));
  CHECK(submit_one(sub, f2));
  CHECK(write_one(core, 100));
  CHECK(write_one(core, 110));

  CHECK_EQ(tap.copied_frames(), 0ULL);
  CHECK_EQ(tap.available(), 0ULL);
  ReferenceFrame ref{};
  CHECK(!tap.pop(ref));
  // Write-out and ledger accounting are unchanged by the disabled tee.
  CHECK_EQ(core.output_frames(), 2ULL);
  CHECK_EQ(core.ledger_entries(), 2ULL);

  // Switch on at runtime: frames are copied from now on.
  tap.set_enabled(true);
  CHECK(tap.enabled());
  CHECK(core.has_write_observer());
  const auto f3 = make_frame(3);
  CHECK(submit_one(sub, f3));
  CHECK(write_one(core, 120));
  CHECK_EQ(tap.copied_frames(), 1ULL);
  CHECK_EQ(tap.available(), 1ULL);
  CHECK(tap.pop(ref));
  CHECK(std::memcmp(ref.pcm.data(), f3.data(), kFramePayloadBytes) == 0);

  // Switch back off: no further copies.
  tap.set_enabled(false);
  CHECK(!tap.enabled());
  CHECK(!core.has_write_observer());
  const auto f4 = make_frame(4);
  CHECK(submit_one(sub, f4));
  CHECK(write_one(core, 130));
  CHECK_EQ(tap.copied_frames(), 1ULL);
  CHECK_EQ(tap.available(), 0ULL);
  CHECK_EQ(core.output_frames(), 4ULL);
  CHECK_EQ(core.ledger_entries(), 4ULL);
}

TEST(reference_generation_tracks_playback_generation_and_invalidates_old_frames) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  AecReferenceTap tap(gen, AecReferenceTapConfig{.enabled = true});
  tap.attach(core);

  const auto f1 = make_frame(1);
  const auto f2 = make_frame(2);
  const auto f3 = make_frame(3);
  CHECK(submit_one(sub, f1));
  CHECK(submit_one(sub, f2));
  CHECK(submit_one(sub, f3));
  CHECK(write_one(core, 1'000'000'000ULL));
  CHECK(write_one(core, 1'010'000'000ULL));
  // Two gen-1 reference frames are queued and not yet consumed; the third
  // gen-1 frame is still staged.
  CHECK_EQ(tap.available(), 2ULL);
  CHECK_EQ(tap.reference_generation(), 1ULL);
  CHECK(tap.is_current_generation(1));
  CHECK(!tap.is_current_generation(2));

  // Generation switch: reference_generation follows playback_generation
  // immediately; queued old-generation reference frames are marked invalid.
  gen.store(2, std::memory_order_release);
  CHECK_EQ(tap.reference_generation(), 2ULL);
  CHECK(tap.sync_generation());
  CHECK_EQ(tap.generation_switches(), 1ULL);
  CHECK_EQ(tap.last_invalidated_generation(), 1ULL);
  CHECK_EQ(tap.invalidated_frames(), 2ULL);
  CHECK_EQ(tap.available(), 0ULL);
  CHECK(tap.is_current_generation(2));
  CHECK(!tap.is_current_generation(1));
  ReferenceFrame ref{};
  CHECK(!tap.pop(ref));

  // The staged old-generation frame is filtered by the sink core: it never
  // reaches the device, ledger or reference tee.
  CHECK(!write_one(core, 1'020'000'000ULL));
  CHECK_EQ(core.discarded_stale_frames(), 1ULL);
  CHECK_EQ(tap.copied_frames(), 2ULL);
  CHECK_EQ(core.ledger_entries(), 2ULL);

  // New-generation writes are teed with the new generation and the write
  // cursor continues sample-aligned after the already written rows.
  const auto g2a = make_frame(20);
  const auto g2b = make_frame(21);
  CHECK(submit_one(sub, g2a));
  CHECK(submit_one(sub, g2b));
  CHECK(write_one(core, 2'000'000'000ULL));
  CHECK(write_one(core, 2'010'000'000ULL));
  CHECK(tap.pop(ref));
  CHECK_EQ(ref.header.generation, 2ULL);
  CHECK_EQ(ref.header.start_sample, 2ULL * kFrameSamples);
  CHECK_EQ(ref.header.end_sample, 3ULL * kFrameSamples);
  CHECK_EQ(ref.written_ns, 2'000'000'000ULL);
  CHECK(std::memcmp(ref.pcm.data(), g2a.data(), kFramePayloadBytes) == 0);
  CHECK(tap.pop(ref));
  CHECK_EQ(ref.header.generation, 2ULL);
  CHECK_EQ(ref.header.start_sample, 3ULL * kFrameSamples);
  CHECK_EQ(ref.header.end_sample, 4ULL * kFrameSamples);
  CHECK(std::memcmp(ref.pcm.data(), g2b.data(), kFramePayloadBytes) == 0);
  CHECK(!tap.pop(ref));

  // A write-out whose frame was popped under the old generation but booked
  // after the switch is rejected as stale (and never enqueued).
  const auto g2c = make_frame(22);
  CHECK(submit_one(sub, g2c));
  PlaybackSinkCore::ConsumedFrame pending{};
  CHECK(core.next_output_frame(pending) == PlaybackSinkCore::Outcome::Emitted);
  gen.store(3, std::memory_order_release);
  core.mark_written(pending, 3'000'000'000ULL);
  CHECK_EQ(tap.stale_writeout_frames(), 1ULL);
  CHECK_EQ(tap.available(), 0ULL);
  CHECK(!tap.pop(ref));  // pop syncs the generation switch
  CHECK(!tap.sync_generation());  // idempotent until the next advance
  CHECK_EQ(tap.generation_switches(), 2ULL);
  CHECK_EQ(tap.last_invalidated_generation(), 2ULL);
  CHECK_EQ(tap.reference_generation(), 3ULL);
}

TEST(reference_gap_rises_on_write_out_dropout_and_recovers_on_resume) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  AecReferenceTap tap(gen, AecReferenceTapConfig{.enabled = true});
  tap.attach(core);
  // Parameterised threshold: 3 missing capture frames (>3 triggers gap).
  ReferenceGapDetector gap(ReferenceGapConfig{.max_missing_frames = 3});

  constexpr std::uint64_t kBaseNs = 5'000'000'000ULL;
  constexpr std::uint64_t kStepNs = 10'000'000ULL;
  std::uint64_t t = kBaseNs;
  std::uint8_t tag = 1;

  // Synthetic stream: one write-out + one capture tick per 10 ms frame.
  for (std::size_t i = 0; i < 5; ++i) {
    const auto pcm = make_frame(tag++);
    CHECK(submit_one(sub, pcm));
    CHECK(write_one(core, t));
    ReferenceFrame ref{};
    CHECK(tap.pop(ref));
    gap.on_reference_written(ref);
    gap.on_capture(capture_header(1, t), 1);
    t += kStepNs;
    CHECK(!gap.reference_gap());
  }
  CHECK_EQ(gap.missing_capture_frames(), 1ULL);
  CHECK_EQ(gap.gap_episodes(), 0ULL);

  // Write-out dropout: capture keeps ticking while the tee produces nothing.
  gap.on_capture(capture_header(1, t), 1);
  t += kStepNs;
  CHECK(!gap.reference_gap());
  CHECK_EQ(gap.missing_capture_frames(), 2ULL);
  gap.on_capture(capture_header(1, t), 1);
  t += kStepNs;
  CHECK(!gap.reference_gap());  // exactly at threshold: not yet a gap
  CHECK_EQ(gap.missing_capture_frames(), 3ULL);
  gap.on_capture(capture_header(1, t), 1);
  t += kStepNs;
  CHECK(gap.reference_gap());  // > 3 missing frames -> reference_gap=true
  CHECK_EQ(gap.missing_capture_frames(), 4ULL);
  CHECK_EQ(gap.gap_episodes(), 1ULL);
  gap.on_capture(capture_header(1, t), 1);
  t += kStepNs;
  CHECK(gap.reference_gap());
  CHECK_EQ(gap.gap_episodes(), 1ULL);

  // Writes resume: next reference write clears the gap, capture ticks stay
  // gap-free afterwards.
  const auto resumed = make_frame(tag++);
  CHECK(submit_one(sub, resumed));
  CHECK(write_one(core, t));
  ReferenceFrame ref{};
  CHECK(tap.pop(ref));
  gap.on_reference_written(ref);
  CHECK(!gap.reference_gap());
  CHECK_EQ(gap.missing_capture_frames(), 0ULL);
  gap.on_capture(capture_header(1, t), 1);
  CHECK(!gap.reference_gap());
  CHECK_EQ(gap.missing_capture_frames(), 1ULL);
  CHECK_EQ(gap.gap_episodes(), 1ULL);
}

TEST(reference_gap_default_threshold_is_twenty_frames_and_configurable) {
  ReferenceGapDetector defaults;
  CHECK_EQ(defaults.config().max_missing_frames, 20ULL);  // 200 ms @ 10 ms
  CHECK_EQ(defaults.config().max_drift_ns, 100'000'000ULL);
  CHECK(defaults.config().gap_on_capture_discontinuity);
  CHECK(defaults.config().gap_after_reset);

  FrameHeader h = capture_header(1, 0);
  ReferenceFrame ref{};
  ref.written_ns = 1'000'000'000ULL;
  defaults.on_reference_written(ref);
  for (std::size_t i = 0; i < 20; ++i) {
    defaults.on_capture(h, 1);
    CHECK(!defaults.reference_gap());
  }
  defaults.on_capture(h, 1);  // 21st missing frame > 20
  CHECK(defaults.reference_gap());
  defaults.on_reference_written(ref);
  CHECK(!defaults.reference_gap());

  // Thresholds are parameterised, including 0 (no missing frame tolerated).
  ReferenceGapDetector tight(ReferenceGapConfig{.max_missing_frames = 2});
  tight.on_reference_written(ref);
  tight.on_capture(h, 1);
  tight.on_capture(h, 1);
  CHECK(!tight.reference_gap());
  tight.on_capture(h, 1);
  CHECK(tight.reference_gap());
  tight.on_reference_written(ref);
  CHECK(!tight.reference_gap());
}

TEST(reference_gap_flags_discontinuity_reset_drift_and_skips_idle_windows) {
  FrameHeader h = capture_header(1, 0);
  ReferenceFrame ref{};
  ref.written_ns = 1'000'000'000ULL;

  // Capture discontinuity and capture-generation bump flag a gap until the
  // next reference write-out.
  ReferenceGapDetector gap(ReferenceGapConfig{.max_missing_frames = 1000});
  gap.on_reference_written(ref);
  CHECK(!gap.reference_gap());
  FrameHeader disc = h;
  disc.discontinuity = true;
  gap.on_capture(disc, 1);
  CHECK(gap.reference_gap());
  gap.on_reference_written(ref);
  CHECK(!gap.reference_gap());
  gap.on_capture(h, 1);
  CHECK(!gap.reference_gap());
  gap.on_capture(h, 2);  // capture generation changed (AudioSource reopen)
  CHECK(gap.reference_gap());
  gap.on_reference_written(ref);
  CHECK(!gap.reference_gap());

  // AEC reset: gap holds until the first reference frame arrives.
  gap.on_aec_reset();
  CHECK(gap.reference_gap());
  gap.on_capture(h, 2);
  CHECK(gap.reference_gap());
  gap.on_reference_written(ref);
  CHECK(!gap.reference_gap());

  // Clock drift: alignment offset moves > 100 ms from its baseline.
  FrameHeader c1 = capture_header(1, 1'010'000'000ULL);  // lag +10 ms anchor
  gap.on_reference_written(ref);
  gap.on_capture(c1, 2);
  CHECK(!gap.reference_gap());
  FrameHeader c2 = capture_header(1, 1'090'000'000ULL);  // lag +90 ms (delta 80)
  gap.on_capture(c2, 2);
  CHECK(!gap.reference_gap());
  FrameHeader c3 = capture_header(1, 1'120'000'000ULL);  // lag +120 ms (delta 110)
  gap.on_capture(c3, 2);
  CHECK(gap.reference_gap());
  gap.on_reference_written(ref);
  CHECK(!gap.reference_gap());

  // Expected idle windows (EOS tail / startup zero fill) do not raise the
  // dropout gap; leaving idle restarts the missing-frame window.
  ReferenceGapDetector idle_gap(ReferenceGapConfig{.max_missing_frames = 3});
  idle_gap.on_reference_written(ref);
  idle_gap.set_playback_idle(true);
  CHECK(idle_gap.playback_idle());
  for (std::size_t i = 0; i < 10; ++i) idle_gap.on_capture(h, 1);
  CHECK(!idle_gap.reference_gap());
  CHECK_EQ(idle_gap.missing_capture_frames(), 0ULL);
  idle_gap.set_playback_idle(false);
  CHECK(!idle_gap.playback_idle());
  for (std::size_t i = 0; i < 4; ++i) idle_gap.on_capture(h, 1);
  CHECK(idle_gap.reference_gap());

  // Startup idle window: early writes before sink.start() (and capture
  // discontinuities while idle) must not leave idle or raise a gap; only an
  // explicit set_playback_idle(false) restarts timing from a fresh reference.
  ReferenceGapDetector startup(ReferenceGapConfig{.max_missing_frames = 1,
                                                  .max_drift_ns = 0});
  startup.set_playback_idle(true);
  ReferenceFrame early{};
  early.written_ns = 900'000'000ULL;
  early.header.sequence = 0;
  startup.on_reference_written(early);
  CHECK(startup.playback_idle());
  FrameHeader early_disc = capture_header(1, 100'000'000ULL);
  early_disc.discontinuity = true;
  startup.on_capture(early_disc, 1);
  CHECK(!startup.reference_gap());
  CHECK_EQ(startup.gap_episodes(), 0ULL);
  startup.set_playback_idle(false);
  CHECK(!startup.playback_idle());
  FrameHeader active = capture_header(1, 500'000'000ULL);
  startup.on_capture(active, 1);  // one missing frame (max=1): not yet a gap
  CHECK(!startup.reference_gap());
  startup.on_capture(active, 1);  // second missing frame: gap
  CHECK(startup.reference_gap());
  ReferenceFrame fresh{};
  fresh.written_ns = 510'000'000ULL;
  fresh.header.sequence = 1;
  startup.on_reference_written(fresh);
  CHECK(!startup.reference_gap());
  FrameHeader after = capture_header(1, 520'000'000ULL);
  startup.on_capture(after, 1);  // fresh anchor, no drift gap (max_drift=0 disabled)
  CHECK(!startup.reference_gap());
}

TEST(reference_tap_purge_queued_drops_pre_reset_frames) {
  Staging st;
  PlaybackController ctl(st.ring);
  std::atomic<std::uint64_t> gen{1};
  BackpressureSubmitter sub(ctl, st.ring, gen);
  PlaybackSinkCore core(st.ring, gen);
  AecReferenceTap tap(gen, AecReferenceTapConfig{.enabled = true});
  tap.attach(core);

  CHECK_EQ(tap.purge_queued(), std::size_t{0});
  const auto f1 = make_frame(7);
  const auto f2 = make_frame(8);
  CHECK(submit_one(sub, f1));
  CHECK(submit_one(sub, f2));
  CHECK(write_one(core, 1'000'000'000ULL));
  CHECK(write_one(core, 1'010'000'000ULL));
  CHECK_EQ(tap.available(), 2ULL);

  // AEC reset drops queued pre-reset reference frames.
  CHECK_EQ(tap.purge_queued(), std::size_t{2});
  CHECK_EQ(tap.available(), 0ULL);
  CHECK_EQ(tap.invalidated_frames(), 2ULL);
  ReferenceFrame ref{};
  CHECK(!tap.pop(ref));

  // Writes completed after the purge are delivered normally.
  const auto f3 = make_frame(9);
  CHECK(submit_one(sub, f3));
  CHECK(write_one(core, 1'020'000'000ULL));
  CHECK(tap.pop(ref));
  CHECK_EQ(ref.written_ns, 1'020'000'000ULL);
  CHECK_EQ(ref.header.generation, 1ULL);
  CHECK(std::memcmp(ref.pcm.data(), f3.data(), kFramePayloadBytes) == 0);
  CHECK(!tap.pop(ref));
  CHECK_EQ(tap.generation_switches(), 0ULL);
}

int main() { return diis::test::run_all(); }
