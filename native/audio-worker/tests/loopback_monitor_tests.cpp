// Issue #77 (P6-V8) CI unit tests — PipeWire-free external-loopback tone-band
// metric and physical-silence detector (E3 model of the TEST-BRG-008 external
// measurement instrument; no E4 physical claim).
#include <cmath>
#include <cstdint>
#include <vector>

#include "loopback_silence_monitor.h"
#include "test_framework.h"

using namespace diis::audio;

namespace {

constexpr std::uint32_t kRate = 48000;
constexpr std::uint16_t kChannels = 2;
constexpr std::size_t kSamples = 480;
constexpr double kPi = 3.14159265358979323846;

std::vector<std::uint8_t> make_tone(double freq_hz, double amplitude,
                                    double offset_hz = 0.0) {
  std::vector<std::uint8_t> out(kSamples * kChannels * 2);
  for (std::size_t i = 0; i < kSamples; ++i) {
    double t = static_cast<double>(i) / kRate;
    double v = amplitude * std::sin(2.0 * kPi * freq_hz * t);
    if (offset_hz > 0.0) v += 0.5 * std::sin(2.0 * kPi * offset_hz * t);
    v = v > 1.0 ? 1.0 : (v < -1.0 ? -1.0 : v);
    const auto s = static_cast<std::int16_t>(std::lround(v * 32767.0));
    for (std::uint16_t ch = 0; ch < kChannels; ++ch) {
      const std::size_t idx = (i * kChannels + ch) * 2;
      out[idx] = static_cast<std::uint8_t>(s & 0xff);
      out[idx + 1] = static_cast<std::uint8_t>((static_cast<std::uint16_t>(s) >> 8) & 0xff);
    }
  }
  return out;
}

std::vector<std::uint8_t> silence() {
  return std::vector<std::uint8_t>(kSamples * kChannels * 2, 0);
}

bool near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }

}  // namespace

TEST(tone_band_dbfs_reads_full_scale_sine_at_zero_db) {
  const auto frame = make_tone(2000.0, 1.0);
  const double db = tone_band_dbfs(frame.data(), frame.size(), kRate, kChannels, 2000.0);
  CHECK(near(db, 0.0, 0.2));
}

TEST(tone_band_dbfs_scales_with_amplitude_and_rejects_off_band) {
  const auto frame = make_tone(2000.0, 0.5);
  const double db = tone_band_dbfs(frame.data(), frame.size(), kRate, kChannels, 2000.0);
  CHECK(near(db, -6.02, 0.3));
  // A 3000 Hz stimulus must not read as the 2000 Hz playback probe.
  const auto stim = make_tone(3000.0, 0.8);
  CHECK(tone_band_dbfs(stim.data(), stim.size(), kRate, kChannels, 2000.0) < -60.0);
  CHECK(tone_band_dbfs(stim.data(), stim.size(), kRate, kChannels, 3000.0) > -4.0);
}

TEST(tone_band_dbfs_suppresses_low_frequency_ambient_leakage) {
  const auto frame = make_tone(50.0, 0.5, 2000.0);  // 50 Hz hum + quiet 2 kHz tone
  const double db = tone_band_dbfs(frame.data(), frame.size(), kRate, kChannels, 2000.0);
  // The 2 kHz component is 0.5 amplitude under a 10x stronger 50 Hz hum; a
  // rectangular window leaked this into the probe bin, Hann keeps it separate.
  CHECK(db > -10.0 && db < 0.0);
  const auto hum_only = make_tone(50.0, 0.5);
  CHECK(tone_band_dbfs(hum_only.data(), hum_only.size(), kRate, kChannels, 2000.0) < -55.0);
}

TEST(tone_band_dbfs_floor_and_invalid_input) {
  const auto zeros = silence();
  CHECK_EQ(tone_band_dbfs(zeros.data(), zeros.size(), kRate, kChannels, 2000.0), -120.0);
  CHECK_EQ(tone_band_dbfs(nullptr, 0, kRate, kChannels, 2000.0), -120.0);
  CHECK_EQ(tone_band_dbfs(zeros.data(), 0, kRate, kChannels, 2000.0), -120.0);
  CHECK_EQ(tone_band_dbfs(zeros.data(), zeros.size(), kRate, 0, 2000.0), -120.0);
}

TEST(silence_monitor_requires_hold_and_reports_conservative_point) {
  LoopbackSilenceMonitor mon(LoopbackSilenceConfig{-55.0, 5});
  CHECK(!mon.feed(1'000, -80.0));  // not armed: ignored
  mon.arm(500'000'000);
  mon.arm(600'000'000);  // idempotent: first accepted_ns wins
  CHECK_EQ(mon.accepted_ns(), 500'000'000ULL);
  for (int i = 0; i < 4; ++i) CHECK(!mon.feed(510'000'000 + i * 10'000'000ULL, -80.0));
  CHECK_EQ(mon.quiet_frames(), 4u);
  CHECK_EQ(mon.onset_ns(), 510'000'000ULL);
  CHECK(mon.feed(550'000'000, -80.0));
  CHECK(mon.confirmed());
  CHECK_EQ(mon.confirmed_ns(), 550'000'000ULL);
  CHECK(mon.feed(560'000'000, -20.0));  // stays confirmed
  CHECK_EQ(mon.confirmed_ns(), 550'000'000ULL);
}

TEST(silence_monitor_resets_on_tone_or_discontinuity) {
  LoopbackSilenceMonitor mon(LoopbackSilenceConfig{-55.0, 5});
  mon.arm(1);
  CHECK(!mon.feed(10, -80.0));
  CHECK(!mon.feed(20, -80.0));
  CHECK(!mon.feed(30, -20.0));  // tone: run resets, breaks counted
  CHECK_EQ(mon.quiet_frames(), 0u);
  CHECK_EQ(mon.breaks(), 1u);
  CHECK(!mon.feed(40, -80.0));
  CHECK(!mon.feed(50, -80.0, true));  // discontinuity: run resets
  CHECK_EQ(mon.quiet_frames(), 0u);
  CHECK_EQ(mon.breaks(), 2u);
  for (int i = 0; i < 5; ++i) CHECK(!mon.feed(60 + i * 10, -70.0) || i == 4);
  CHECK_EQ(mon.onset_ns(), 60ULL);
  CHECK_EQ(mon.confirmed_ns(), 100ULL);
  CHECK_EQ(mon.breaks(), 2u);
}

TEST(silence_monitor_threshold_is_strict) {
  LoopbackSilenceMonitor mon(LoopbackSilenceConfig{-55.0, 1});
  mon.arm(1);
  CHECK(!mon.feed(10, -55.0));  // equal is not below threshold
  CHECK(mon.feed(20, -55.1));
}

int main() { return diis::test::run_all(); }
