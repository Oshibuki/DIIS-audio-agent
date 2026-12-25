#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "fake_engine.h"
#include "frame_ring.h"
#include "resampler.h"
#include "ring_layout.h"
#include "session.h"
#include "shared_ring.h"
#include "test_framework.h"
#ifdef DIIS_ASR_HAS_SHERPA
#include "sherpa_engine.h"
#endif

namespace {

constexpr double kPi = 3.14159265358979323846;

std::vector<std::int16_t> stereo_tone(double frequency, double amplitude, std::size_t frames,
                                      int sample_rate = 48000) {
  std::vector<std::int16_t> samples(frames * 2);
  for (std::size_t i = 0; i < frames; ++i) {
    const auto value = static_cast<std::int16_t>(
        std::lround(amplitude * std::sin(2.0 * kPi * frequency * static_cast<double>(i) / sample_rate)));
    samples[2 * i] = value;
    samples[2 * i + 1] = value;
  }
  return samples;
}

double rms(const std::vector<std::int16_t>& samples, std::size_t skip) {
  double sum = 0.0;
  std::size_t count = 0;
  for (std::size_t i = skip; i < samples.size(); ++i) {
    sum += static_cast<double>(samples[i]) * static_cast<double>(samples[i]);
    ++count;
  }
  return count == 0 ? 0.0 : std::sqrt(sum / static_cast<double>(count));
}

std::size_t zero_crossings(const std::vector<std::int16_t>& samples, std::size_t skip) {
  std::size_t crossings = 0;
  for (std::size_t i = skip + 1; i < samples.size(); ++i) {
    if ((samples[i - 1] < 0 && samples[i] >= 0) || (samples[i - 1] >= 0 && samples[i] < 0)) {
      ++crossings;
    }
  }
  return crossings;
}

struct FrameSpec {
  std::uint64_t sequence = 0;
  std::uint64_t generation = 1;
  std::uint64_t start_sample = 0;
  std::uint64_t end_sample = 0;
  std::uint16_t sample_rate = 16000;
  std::uint16_t channels = 1;
  bool discontinuity = false;
};

std::size_t frame_payload_bytes(const FrameSpec& spec) {
  return static_cast<std::size_t>(spec.sample_rate / 100) * spec.channels * 2;
}

void enqueue(diis::audio::FrameRing& frames, const FrameSpec& spec) {
  std::vector<std::int16_t> pcm(frame_payload_bytes(spec) / sizeof(std::int16_t), 1000);
  diis::audio::FrameHeader header{};
  header.generation = spec.generation;
  header.sequence = spec.sequence;
  header.start_sample = spec.start_sample;
  header.end_sample = spec.end_sample;
  header.sample_rate = spec.sample_rate;
  header.channels = spec.channels;
  header.discontinuity = spec.discontinuity;
  CHECK(frames.push(header, pcm.data(), pcm.size() * sizeof(std::int16_t)));
}

diis::asr::FramePush meta(const FrameSpec& spec) {
  diis::asr::FramePush push;
  push.sequence = spec.sequence;
  push.start_sample = spec.start_sample;
  push.end_sample = spec.end_sample;
  push.generation = spec.generation;
  push.discontinuity = spec.discontinuity;
  push.byte_length = static_cast<std::uint32_t>(frame_payload_bytes(spec));
  return push;
}

FrameSpec frame_at(std::uint64_t index, std::uint16_t sample_rate = 16000) {
  const std::uint64_t samples = static_cast<std::uint64_t>(sample_rate / 100);
  FrameSpec spec;
  spec.sequence = index;
  spec.start_sample = index * samples;
  spec.end_sample = (index + 1) * samples;
  spec.sample_rate = sample_rate;
  spec.channels = sample_rate == 48000 ? 2 : 1;
  return spec;
}

}  // namespace

TEST(resampler_preserves_tone_amplitude_and_frequency) {
  diis::asr::MonoResampler resampler;
  std::string error;
  CHECK(resampler.configure(48000, 2, &error));
  CHECK_EQ(resampler.ratio(), 3);

  const double amplitude = 10000.0;
  std::vector<std::int16_t> output;
  const auto block = stereo_tone(1000.0, amplitude, 480);
  for (int i = 0; i < 100; ++i) {
    const auto chunk = resampler.process(reinterpret_cast<const std::uint8_t*>(block.data()),
                                         block.size() * sizeof(std::int16_t));
    CHECK_EQ(chunk.size(), 160u);
    output.insert(output.end(), chunk.begin(), chunk.end());
  }
  CHECK_EQ(output.size(), 16000u);

  const double expected_rms = amplitude / std::sqrt(2.0);
  const double measured = rms(output, 2000);
  CHECK(std::abs(measured - expected_rms) / expected_rms < 0.05);

  const std::size_t crossings = zero_crossings(output, 2000);
  const double estimated_hz = static_cast<double>(crossings) / 2.0 /
                              (static_cast<double>(output.size() - 2000) / 16000.0);
  CHECK(std::abs(estimated_hz - 1000.0) < 50.0);
}

TEST(resampler_rejects_alias_band) {
  diis::asr::MonoResampler resampler;
  std::string error;
  CHECK(resampler.configure(48000, 2, &error));
  const auto block = stereo_tone(20000.0, 10000.0, 480);
  std::vector<std::int16_t> output;
  for (int i = 0; i < 100; ++i) {
    const auto chunk = resampler.process(reinterpret_cast<const std::uint8_t*>(block.data()),
                                         block.size() * sizeof(std::int16_t));
    output.insert(output.end(), chunk.begin(), chunk.end());
  }
  CHECK(rms(output, 2000) < 500.0);
}

TEST(resampler_passthrough_at_16k_mono) {
  diis::asr::MonoResampler resampler;
  std::string error;
  CHECK(resampler.configure(16000, 1, &error));
  CHECK_EQ(resampler.ratio(), 1);
  std::vector<std::int16_t> input(160);
  for (std::size_t i = 0; i < input.size(); ++i) input[i] = static_cast<std::int16_t>(i * 100 - 8000);
  const auto output = resampler.process(reinterpret_cast<const std::uint8_t*>(input.data()),
                                        input.size() * sizeof(std::int16_t));
  CHECK_EQ(output.size(), input.size());
  for (std::size_t i = 0; i < input.size(); ++i) CHECK_EQ(output[i], input[i]);
}

TEST(ring_layout_matches_frame_ring_geometry) {
  const auto layout = diis::asr::current_ring_layout();
  CHECK_EQ(layout.ctrl_size, sizeof(diis::audio::RingControl));
  CHECK_EQ(layout.slot_bytes, sizeof(diis::audio::FrameSlot));
  CHECK_EQ(diis::audio::FrameRing::required_bytes(8), layout.ctrl_size + 8 * layout.slot_bytes);
  CHECK(layout.write_pos_offset < layout.ctrl_size);
  CHECK(layout.payload_offset + diis::audio::kMaxPayloadBytes <= layout.slot_bytes);
  CHECK(layout.payload_bytes_offset < layout.payload_offset);
}

TEST(session_partial_final_and_range) {
  diis::asr::FakeAsrEngine engine;
  diis::asr::EngineConfig config{};
  config.partial_interval_samples = 160;
  CHECK(engine.init(config));

  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 7, &error));

  auto ring = diis::audio::create_shared_ring(8);
  CHECK(ring.region != nullptr);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  diis::asr::RingConfig ring_config{"mic", 1, 48000, 2};
  CHECK(session.attach_ring(std::move(ring), ring_config, &error));
  CHECK(session.claim("u1", &error));

  std::vector<std::int16_t> pcm(480 * 2, 1000);
  std::vector<diis::asr::SessionEvent> events;
  for (std::uint64_t i = 0; i < 5; ++i) {
    diis::audio::FrameHeader header{};
    header.generation = 1;
    header.sequence = i;
    header.start_sample = i * 480;
    header.end_sample = header.start_sample + 480;
    header.sample_rate = 48000;
    header.channels = 2;
    CHECK(frames.push(header, pcm.data(), pcm.size() * sizeof(std::int16_t)));

    diis::asr::FramePush push;
    push.sequence = i;
    push.start_sample = header.start_sample;
    push.end_sample = header.end_sample;
    push.generation = 1;
    push.byte_length = static_cast<std::uint32_t>(pcm.size() * sizeof(std::int16_t));
    CHECK(session.push(push) == diis::asr::PushResult::Accepted);
    for (auto& event : session.drain_events()) events.push_back(event);
  }
  CHECK_EQ(events.size(), 5u);
  for (std::size_t i = 0; i < events.size(); ++i) {
    CHECK(events[i].kind == diis::asr::SessionEvent::Kind::Partial);
    CHECK_EQ(events[i].revision, static_cast<std::uint32_t>(i));
    CHECK_EQ(events[i].epoch, 7u);
    CHECK_EQ(events[i].start_sample, 0u);
    CHECK_EQ(events[i].end_sample, (i + 1) * 160);
  }

  CHECK(session.finalize("u1") == diis::asr::AsrSession::FinalizeResult::Final);
  const auto final_events = session.drain_events();
  CHECK_EQ(final_events.size(), 1u);
  CHECK(final_events[0].kind == diis::asr::SessionEvent::Kind::Final);
  CHECK_EQ(final_events[0].revision, 5u);
  CHECK_EQ(final_events[0].start_sample, 0u);
  CHECK_EQ(final_events[0].end_sample, 800u);
  CHECK_EQ(session.stats().partial_count, 5u);
  CHECK_EQ(session.stats().final_count, 1u);
}

TEST(session_pins_wildcard_generation_on_first_frame) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  diis::asr::RingConfig ring_config{"mic", 0, 48000, 2};
  CHECK(session.attach_ring(std::move(ring), ring_config, &error));
  CHECK(session.claim("u1", &error));

  std::vector<std::int16_t> pcm(480 * 2, 1000);
  diis::audio::FrameHeader header{};
  header.generation = 5;
  header.sequence = 0;
  header.start_sample = 0;
  header.end_sample = 480;
  header.sample_rate = 48000;
  header.channels = 2;
  CHECK(frames.push(header, pcm.data(), pcm.size() * sizeof(std::int16_t)));
  diis::asr::FramePush push;
  push.sequence = 0;
  push.end_sample = 480;
  push.generation = 5;
  push.byte_length = static_cast<std::uint32_t>(pcm.size() * sizeof(std::int16_t));
  CHECK(session.push(push) == diis::asr::PushResult::Accepted);
  const auto events = session.drain_events();
  CHECK_EQ(events.size(), 1u);
  CHECK_EQ(events[0].generation, 5u);

  header.generation = 2;
  header.sequence = 1;
  header.start_sample = 480;
  header.end_sample = 960;
  CHECK(frames.push(header, pcm.data(), pcm.size() * sizeof(std::int16_t)));
  push.sequence = 1;
  push.start_sample = 480;
  push.end_sample = 960;
  push.generation = 2;
  CHECK(session.push(push) == diis::asr::PushResult::StaleGeneration);
  CHECK(session.stats().rejected_stale_frames > 0);
}

TEST(session_rejects_stale_generation_frames) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  diis::asr::RingConfig ring_config{"mic", 1, 48000, 2};
  CHECK(session.attach_ring(std::move(ring), ring_config, &error));
  CHECK(session.claim("u1", &error));

  auto spec = frame_at(0, 48000);
  spec.generation = 2;
  enqueue(frames, spec);
  CHECK(session.push(meta(spec)) == diis::asr::PushResult::StaleGeneration);
  CHECK(session.stats().rejected_stale_frames > 0);
}

TEST(session_prime_buffers_without_events_and_replays_on_claim) {
  diis::asr::FakeAsrEngine engine;
  diis::asr::EngineConfig config{};
  config.partial_interval_samples = 160;
  CHECK(engine.init(config));

  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 3, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.prime(0, &error) == diis::asr::PrimeResult::Primed);
  CHECK(session.state() == diis::asr::SessionState::PRIMED);

  for (std::uint64_t i = 0; i < 3; ++i) {
    const auto spec = frame_at(i);
    enqueue(frames, spec);
    CHECK(session.push(meta(spec)) == diis::asr::PushResult::Accepted);
  }
  CHECK(session.drain_events().empty());
  CHECK_EQ(session.primed_frames(), 3u);
  CHECK_EQ(session.stats().partial_count, 0u);

  CHECK(session.claim("u1", &error));
  CHECK(session.state() == diis::asr::SessionState::CLAIMED);
  CHECK_EQ(session.primed_frames(), 0u);

  const auto spec = frame_at(3);
  enqueue(frames, spec);
  CHECK(session.push(meta(spec)) == diis::asr::PushResult::Accepted);
  const auto events = session.drain_events();
  CHECK_EQ(events.size(), 1u);
  CHECK(events[0].kind == diis::asr::SessionEvent::Kind::Partial);
  CHECK_EQ(events[0].start_sample, 0u);
  CHECK_EQ(events[0].end_sample, 640u);
  CHECK_EQ(events[0].text, std::string("部分结果 640"));
  CHECK_EQ(events[0].epoch, 3u);
}

TEST(session_prime_retains_last_two_seconds) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.prime(0, &error) == diis::asr::PrimeResult::Primed);

  for (std::uint64_t i = 0; i < 205; ++i) {
    const auto spec = frame_at(i);
    enqueue(frames, spec);
    CHECK(session.push(meta(spec)) == diis::asr::PushResult::Accepted);
  }
  CHECK_EQ(session.primed_frames(), diis::asr::AsrSession::kPreRollFrames);

  CHECK(session.claim("u1", &error));
  const auto spec = frame_at(205);
  enqueue(frames, spec);
  CHECK(session.push(meta(spec)) == diis::asr::PushResult::Accepted);
  const auto events = session.drain_events();
  CHECK_EQ(events.size(), 1u);
  // 205 pushed frames, only the most recent 200 (frames 5..204) survive.
  CHECK_EQ(events[0].start_sample, 5u * 160u);
  CHECK_EQ(events[0].end_sample, 206u * 160u);
  CHECK_EQ(events[0].text, std::string("部分结果 32160"));
}

TEST(session_claim_ownership_has_no_crosstalk) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));

  for (int utterance = 0; utterance < 2; ++utterance) {
    const std::string id = utterance == 0 ? "u1" : "u2";
    CHECK(session.claim(id, &error));
    for (std::uint64_t i = 0; i < 2; ++i) {
      const auto spec = frame_at(static_cast<std::uint64_t>(utterance) * 2 + i);
      enqueue(frames, spec);
      CHECK(session.push(meta(spec)) == diis::asr::PushResult::Accepted);
    }
    CHECK(session.finalize(id) == diis::asr::AsrSession::FinalizeResult::Final);
    const auto events = session.drain_events();
    CHECK_EQ(events.size(), 3u);  // two partials + one final
    for (const auto& event : events) CHECK_EQ(event.utterance_id, id);
    CHECK_EQ(events.back().kind, diis::asr::SessionEvent::Kind::Final);
  }
}

TEST(session_release_stops_events_and_is_idempotent) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.claim("u1", &error));

  const auto first = frame_at(0);
  enqueue(frames, first);
  CHECK(session.push(meta(first)) == diis::asr::PushResult::Accepted);
  CHECK_EQ(session.drain_events().size(), 1u);

  CHECK(session.release("u1"));
  CHECK(!session.release("u1"));
  CHECK(session.state() == diis::asr::SessionState::IDLE);

  for (std::uint64_t i = 1; i < 3; ++i) {
    const auto spec = frame_at(i);
    enqueue(frames, spec);
    CHECK(session.push(meta(spec)) == diis::asr::PushResult::Ignored);
  }
  CHECK(session.drain_events().empty());
  CHECK(session.finalize("u1") == diis::asr::AsrSession::FinalizeResult::Rejected);
  CHECK_EQ(session.stats().final_count, 0u);
  CHECK_EQ(session.stats().error_count, 0u);
}

TEST(session_release_ignores_other_utterance) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.claim("u1", &error));

  CHECK(!session.release("u2"));
  CHECK(session.state() == diis::asr::SessionState::CLAIMED);
  CHECK(session.stats().ignored_events > 0);
  const auto spec = frame_at(0);
  enqueue(frames, spec);
  CHECK(session.push(meta(spec)) == diis::asr::PushResult::Accepted);
}

TEST(session_reset_clears_residual_text) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.claim("u1", &error));
  for (std::uint64_t i = 0; i < 3; ++i) {
    const auto spec = frame_at(i);
    enqueue(frames, spec);
    CHECK(session.push(meta(spec)) == diis::asr::PushResult::Accepted);
  }
  CHECK_EQ(session.drain_events().size(), 3u);

  session.reset();
  session.reset();  // idempotent
  CHECK(session.state() == diis::asr::SessionState::IDLE);
  CHECK(session.drain_events().empty());

  CHECK(session.claim("u2", &error));
  const auto spec = frame_at(0);
  enqueue(frames, spec);
  CHECK(session.push(meta(spec)) == diis::asr::PushResult::Accepted);
  const auto events = session.drain_events();
  CHECK_EQ(events.size(), 1u);
  CHECK_EQ(events[0].utterance_id, std::string("u2"));
  CHECK_EQ(events[0].text, std::string("部分结果 160"));
  CHECK_EQ(events[0].start_sample, 0u);
}

TEST(session_reset_discards_unconsumed_ring_frames) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.claim("u1", &error));

  const auto stale = frame_at(0);
  enqueue(frames, stale);
  session.reset();

  CHECK(session.claim("u2", &error));
  const auto fresh = frame_at(1);
  enqueue(frames, fresh);
  CHECK(session.push(meta(fresh)) == diis::asr::PushResult::Accepted);
  const auto events = session.drain_events();
  CHECK_EQ(events.size(), 1u);
  CHECK_EQ(events[0].start_sample, 160u);
  CHECK_EQ(events[0].text, std::string("部分结果 160"));
}

TEST(session_rejects_stale_epoch_and_generation) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 7, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.claim("u1", &error));

  const auto spec = frame_at(0);
  enqueue(frames, spec);
  auto stale_epoch = meta(spec);
  stale_epoch.has_epoch = true;
  stale_epoch.epoch = 6;
  CHECK(session.push(stale_epoch) == diis::asr::PushResult::StaleEpoch);
  CHECK_EQ(session.stats().rejected_stale_epochs, 1u);

  auto current_epoch = meta(spec);
  current_epoch.has_epoch = true;
  current_epoch.epoch = 7;
  CHECK(session.push(current_epoch) == diis::asr::PushResult::Accepted);

  auto stale_generation = frame_at(1);
  stale_generation.generation = 2;
  enqueue(frames, stale_generation);
  CHECK(session.push(meta(stale_generation)) == diis::asr::PushResult::StaleGeneration);
  CHECK(session.stats().rejected_stale_frames > 0);
}

TEST(session_ring_overflow_marks_discontinuity_on_next_event) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(2);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.claim("u1", &error));

  for (std::uint64_t i = 0; i < 3; ++i) enqueue(frames, frame_at(i));
  CHECK_EQ(frames.dropped(), 1u);

  const auto spec = frame_at(1);
  CHECK(session.push(meta(spec)) == diis::asr::PushResult::Accepted);
  auto events = session.drain_events();
  CHECK_EQ(events.size(), 1u);
  CHECK(events[0].discontinuity);
  CHECK_EQ(session.stats().ring_overflows, 1u);
  CHECK_EQ(session.stats().discontinuity_count, 1u);

  const auto next = frame_at(2);
  CHECK(session.push(meta(next)) == diis::asr::PushResult::Accepted);
  events = session.drain_events();
  CHECK_EQ(events.size(), 1u);
  CHECK(!events[0].discontinuity);
}

TEST(session_counts_backpressure_reported_by_client) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.claim("u1", &error));

  const auto spec = frame_at(0);
  enqueue(frames, spec);
  auto push = meta(spec);
  push.backpressure = true;
  CHECK(session.push(push) == diis::asr::PushResult::Accepted);
  CHECK_EQ(session.stats().backpressure_count, 1u);
}

TEST(session_close_is_idempotent_and_silent) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.claim("u1", &error));
  const auto spec = frame_at(0);
  enqueue(frames, spec);
  CHECK(session.push(meta(spec)) == diis::asr::PushResult::Accepted);
  CHECK_EQ(session.drain_events().size(), 1u);

  session.close();
  session.close();
  CHECK(session.state() == diis::asr::SessionState::CLOSED);
  CHECK(session.push(meta(spec)) == diis::asr::PushResult::Ignored);
  CHECK(session.drain_events().empty());
  CHECK(session.finalize("u1") == diis::asr::AsrSession::FinalizeResult::Rejected);
  session.reset();
  CHECK(session.state() == diis::asr::SessionState::CLOSED);
}

TEST(session_claim_discards_frames_left_from_previous_utterance) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));

  CHECK(session.claim("u1", &error));
  const auto first = frame_at(0);
  enqueue(frames, first);
  CHECK(session.push(meta(first)) == diis::asr::PushResult::Accepted);
  CHECK_EQ(session.drain_events().size(), 1u);
  CHECK(session.release("u1"));

  // Written and pushed while IDLE: consumed but not part of any utterance.
  const auto stale = frame_at(1);
  enqueue(frames, stale);
  CHECK(session.push(meta(stale)) == diis::asr::PushResult::Ignored);

  CHECK(session.claim("u2", &error));
  const auto fresh = frame_at(2);
  enqueue(frames, fresh);
  CHECK(session.push(meta(fresh)) == diis::asr::PushResult::Accepted);
  const auto events = session.drain_events();
  CHECK_EQ(events.size(), 1u);
  CHECK_EQ(events[0].utterance_id, std::string("u2"));
  CHECK_EQ(events[0].start_sample, 2u * 160u);
  CHECK_EQ(events[0].end_sample, 3u * 160u);
}


namespace {

class FinalThenPartialEngine : public diis::asr::IAsrEngine {
 public:
  bool init(const diis::asr::EngineConfig&) override { return true; }
  void accept(const std::int16_t*, std::size_t, bool) override {}
  std::vector<diis::asr::Hypothesis> take() override {
    return {{diis::asr::Hypothesis::Kind::Final, "final"},
            {diis::asr::Hypothesis::Kind::Partial, "late partial"}};
  }
  void reset() override {}
  diis::asr::EngineStats stats() const override { return {}; }
};

}  // namespace

TEST(session_final_is_terminal) {
  FinalThenPartialEngine engine;
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.claim("u1", &error));
  CHECK(session.finalize("u1") == diis::asr::AsrSession::FinalizeResult::Final);
  const auto events = session.drain_events();
  CHECK_EQ(events.size(), 1u);
  CHECK(events[0].kind == diis::asr::SessionEvent::Kind::Final);
  CHECK_EQ(events[0].text, std::string("final"));
}

TEST(session_prime_rejects_mismatched_window) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));

  enqueue(frames, frame_at(0));
  CHECK(session.prime(1, &error, 160, std::nullopt) == diis::asr::PrimeResult::Invalid);
  CHECK(session.state() == diis::asr::SessionState::IDLE);

  session.reset();
  enqueue(frames, frame_at(0));
  CHECK(session.prime(1, &error, 0, 160) == diis::asr::PrimeResult::Primed);
}

TEST(session_finalize_timeout_emits_one_error_and_no_late_final) {
  diis::asr::FakeAsrEngine engine;
  diis::asr::EngineConfig config;
  config.produce_final = false;
  CHECK(engine.init(config));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));

  CHECK(session.claim("u1", &error));
  const auto first = frame_at(0);
  enqueue(frames, first);
  CHECK(session.push(meta(first)) == diis::asr::PushResult::Accepted);
  CHECK(session.finalize("u1") == diis::asr::AsrSession::FinalizeResult::Pending);
  session.abort_finalize();

  auto events = session.drain_events();
  std::size_t finals = 0;
  std::size_t errors = 0;
  for (const auto& event : events) {
    if (event.kind == diis::asr::SessionEvent::Kind::Final) ++finals;
    if (event.kind == diis::asr::SessionEvent::Kind::Error) {
      ++errors;
      CHECK_EQ(event.utterance_id, std::string("u1"));
      CHECK_EQ(event.error_code, std::string("TIMEOUT"));
      CHECK(event.retryable);
    }
  }
  CHECK_EQ(finals, 0u);
  CHECK_EQ(errors, 1u);
  CHECK(session.state() == diis::asr::SessionState::IDLE);
  CHECK_EQ(session.stats().finalize_timeout_count, 1u);
  CHECK_EQ(session.stats().final_count, 0u);

  // Pushes after the timeout are discarded and cannot surface a late final.
  const auto late = frame_at(1);
  enqueue(frames, late);
  CHECK(session.push(meta(late)) == diis::asr::PushResult::Ignored);
  CHECK(session.drain_events().empty());
}

namespace {

// Simulates sherpa-style endpoint detection: after `final_on_accept`th non-empty
// accept call it emits a final on its own (without finalize()).
class ScriptedEndpointEngine : public diis::asr::IAsrEngine {
 public:
  explicit ScriptedEndpointEngine(int final_on_accept = -1, bool batch_duplicates = false)
      : final_on_accept_(final_on_accept), batch_duplicates_(batch_duplicates) {}

  bool init(const diis::asr::EngineConfig& config) override {
    config_ = config;
    return true;
  }
  void accept(const std::int16_t*, std::size_t samples, bool endpoint_hint) override {
    if (samples > 0) {
      ++accepts_;
      ++stats_.accepts;
    }
    if (endpoint_hint && config_.produce_final && !emitted_final_) {
      emit_final("finalize 文本");
      return;
    }
    if (samples > 0 && final_on_accept_ > 0 && accepts_ >= final_on_accept_ && !emitted_final_) {
      if (batch_duplicates_) {
        pending_.push_back({diis::asr::Hypothesis::Kind::Endpoint, "双轨文本"});
      }
      emit_final("双轨文本");
      if (batch_duplicates_) {
        pending_.push_back({diis::asr::Hypothesis::Kind::Final, "重复 final"});
        pending_.push_back({diis::asr::Hypothesis::Kind::Partial, "迟到 partial"});
      }
    } else if (samples > 0) {
      pending_.push_back({diis::asr::Hypothesis::Kind::Partial, "片段 " + std::to_string(accepts_)});
      ++stats_.partials;
    }
  }
  std::vector<diis::asr::Hypothesis> take() override { return std::move(pending_); }
  void reset() override {
    accepts_ = 0;
    emitted_final_ = false;
    pending_.clear();
  }
  diis::asr::EngineStats stats() const override { return stats_; }

 private:
  void emit_final(const std::string& text) {
    pending_.push_back({diis::asr::Hypothesis::Kind::Final, text});
    ++stats_.finals;
    emitted_final_ = true;
  }

  int final_on_accept_ = -1;
  bool batch_duplicates_ = false;
  diis::asr::EngineConfig config_{};
  int accepts_ = 0;
  bool emitted_final_ = false;
  std::vector<diis::asr::Hypothesis> pending_;
  diis::asr::EngineStats stats_{};
};

std::size_t count_kind(const std::vector<diis::asr::SessionEvent>& events,
                       diis::asr::SessionEvent::Kind kind) {
  std::size_t n = 0;
  for (const auto& e : events) {
    if (e.kind == kind) ++n;
  }
  return n;
}

}  // namespace

TEST(engine_config_default_num_threads_is_conservative_two) {
  diis::asr::EngineConfig config{};
  CHECK_EQ(config.num_threads, 2);
}

TEST(session_endpoint_final_returns_to_idle_and_late_finalize_is_idempotent) {
  ScriptedEndpointEngine engine(2);
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.claim("u1", &error));

  const auto f0 = frame_at(0);
  enqueue(frames, f0);
  CHECK(session.push(meta(f0)) == diis::asr::PushResult::Accepted);
  CHECK_EQ(count_kind(session.drain_events(), diis::asr::SessionEvent::Kind::Final), 0u);
  CHECK(session.state() == diis::asr::SessionState::CLAIMED);

  const auto f1 = frame_at(1);
  enqueue(frames, f1);
  CHECK(session.push(meta(f1)) == diis::asr::PushResult::Accepted);
  const auto events = session.drain_events();
  CHECK_EQ(count_kind(events, diis::asr::SessionEvent::Kind::Final), 1u);
  CHECK_EQ(events.back().kind, diis::asr::SessionEvent::Kind::Final);
  CHECK_EQ(events.back().utterance_id, std::string("u1"));
  CHECK_EQ(events.back().text, std::string("双轨文本"));
  CHECK(session.state() == diis::asr::SessionState::IDLE);
  CHECK_EQ(session.stats().final_count, 1u);

  // Session-layer finalize loses the race and arrives after endpoint final:
  // it must succeed idempotently without emitting a second final.
  CHECK(session.finalize("u1") == diis::asr::AsrSession::FinalizeResult::Final);
  CHECK(session.drain_events().empty());
  CHECK_EQ(session.stats().final_count, 1u);
  CHECK_EQ(session.stats().error_count, 0u);
  CHECK(session.finalize("u-other") == diis::asr::AsrSession::FinalizeResult::Rejected);

  // A fresh claim after endpoint final produces clean u2-only events.
  CHECK(session.claim("u2", &error));
  const auto f2 = frame_at(2);
  enqueue(frames, f2);
  CHECK(session.push(meta(f2)) == diis::asr::PushResult::Accepted);
  const auto u2_events = session.drain_events();
  CHECK(!u2_events.empty());
  for (const auto& e : u2_events) CHECK_EQ(e.utterance_id, std::string("u2"));
}

TEST(session_endpoint_and_finalize_competition_emits_exactly_one_final) {
  // Endpoint kind + Final duplicate + trailing partial in one engine batch:
  // session must emit only the first terminal and drop the rest.
  class BurstEngine final : public diis::asr::IAsrEngine {
   public:
    bool init(const diis::asr::EngineConfig&) override { return true; }
    void accept(const std::int16_t*, std::size_t, bool hint) override { last_hint_ = hint; }
    std::vector<diis::asr::Hypothesis> take() override {
      std::vector<diis::asr::Hypothesis> out;
      if (last_hint_) {
        out.push_back({diis::asr::Hypothesis::Kind::Endpoint, "endpoint 文本"});
        out.push_back({diis::asr::Hypothesis::Kind::Final, "迟到第二 final"});
        out.push_back({diis::asr::Hypothesis::Kind::Partial, "迟到 partial"});
        last_hint_ = false;
      }
      return out;
    }
    void reset() override { last_hint_ = false; }
    diis::asr::EngineStats stats() const override { return {}; }
    bool last_hint_ = false;
  } burst;

  diis::asr::AsrSession session(&burst);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::audio::FrameRing frames(ring.region, ring.capacity);
  CHECK(session.attach_ring(std::move(ring), {"mic", 1, 16000, 1}, &error));
  CHECK(session.claim("u1", &error));

  CHECK(session.finalize("u1") == diis::asr::AsrSession::FinalizeResult::Final);
  const auto events = session.drain_events();
  CHECK_EQ(count_kind(events, diis::asr::SessionEvent::Kind::Final), 1u);
  CHECK_EQ(count_kind(events, diis::asr::SessionEvent::Kind::Error), 0u);
  CHECK_EQ(events.back().text, std::string("endpoint 文本"));
  CHECK(session.state() == diis::asr::SessionState::IDLE);

  // Second finalize while already IDLE after that final: still no extra event.
  CHECK(session.finalize("u1") == diis::asr::AsrSession::FinalizeResult::Final);
  CHECK(session.drain_events().empty());
  CHECK_EQ(session.stats().final_count, 1u);
}

#ifdef DIIS_ASR_HAS_SHERPA
TEST(sherpa_engine_new_segment_after_endpoint_can_finalize) {
  const char* model_dir = std::getenv("DIIS_SHERPA_MODEL_DIR");
  if (model_dir == nullptr || model_dir[0] == '\0') {
    std::fprintf(stderr, "[SKIP] DIIS_SHERPA_MODEL_DIR not set for sherpa segment-reset test\n");
    return;
  }
  diis::asr::EngineConfig cfg{};
  cfg.model_dir = model_dir;
  cfg.num_threads = 2;
  cfg.enable_endpoint = true;
  // Rule 3 cuts purely by utterance length so a synthetic tone deterministically
  // triggers endpoint without relying on recognition text or trailing silence.
  cfg.rule1_trailing_silence_s = 5.0f;
  cfg.rule2_trailing_silence_s = 5.0f;
  cfg.rule3_utterance_length_s = 0.3f;
  diis::asr::SherpaOnlineEngine engine;
  CHECK(engine.init(cfg));

  std::vector<std::int16_t> chunk(1600);  // 100 ms at 16 kHz mono
  for (std::size_t i = 0; i < chunk.size(); ++i) {
    chunk[i] = static_cast<std::int16_t>(
        std::lround(8000.0 * std::sin(2.0 * kPi * 220.0 * static_cast<double>(i) / 16000.0)));
  }

  // Phase A: endpoint fires during pre-roll; AsrSession::replay_pre_roll discards
  // engine->take() and does NOT reset the engine afterwards.
  int discarded_finals = 0;
  for (int i = 0; i < 10 && discarded_finals == 0; ++i) {
    engine.accept(chunk.data(), chunk.size(), false);
    for (const auto& h : engine.take()) {
      if (h.kind == diis::asr::Hypothesis::Kind::Final) ++discarded_finals;
    }
  }
  CHECK_EQ(discarded_finals, 1);

  // Phase B: subsequent utterance segment on the same engine must still be able
  // to emit a final via endpoint or the finalize endpoint_hint fallback.
  int segment_finals = 0;
  for (int i = 0; i < 10 && segment_finals == 0; ++i) {
    engine.accept(chunk.data(), chunk.size(), false);
    for (const auto& h : engine.take()) {
      if (h.kind == diis::asr::Hypothesis::Kind::Final) ++segment_finals;
    }
  }
  if (segment_finals == 0) {
    engine.accept(nullptr, 0, true);
    for (const auto& h : engine.take()) {
      if (h.kind == diis::asr::Hypothesis::Kind::Final) ++segment_finals;
    }
  }
  CHECK_EQ(segment_finals, 1);
}
#endif

int main() { return diis::test::run_all(); }
