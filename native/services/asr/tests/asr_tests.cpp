#include <cmath>
#include <cstdint>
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
  CHECK(session.push(push) == diis::asr::PushResult::Rejected);
  CHECK(session.stats().rejected_stale_frames > 0);
}

TEST(session_rejects_stale_generation_frames) {
  diis::asr::FakeAsrEngine engine;
  CHECK(engine.init(diis::asr::EngineConfig{}));
  diis::asr::AsrSession session(&engine);
  std::string error;
  CHECK(session.open("s1", 1, &error));
  auto ring = diis::audio::create_shared_ring(8);
  diis::asr::RingConfig ring_config{"mic", 1, 48000, 2};
  CHECK(session.attach_ring(std::move(ring), ring_config, &error));
  CHECK(session.claim("u1", &error));

  diis::asr::FramePush push;
  push.sequence = 0;
  push.generation = 2;
  push.byte_length = 1920;
  CHECK(session.push(push) == diis::asr::PushResult::Rejected);
  CHECK(session.stats().rejected_stale_frames > 0);
}

int main() { return diis::test::run_all(); }
