#include <cstdint>

#include "audio_clock.h"
#include "test_framework.h"

using namespace diis::audio;

TEST(clock_cursor_is_monotonic) {
  AudioClock clock(16000);
  clock.on_frames(480, 1'000'000'000);
  CHECK_EQ(clock.tick().total_samples, std::uint64_t{480});
  clock.on_frames(480, 1'030'000'000);
  CHECK_EQ(clock.tick().total_samples, std::uint64_t{960});
  CHECK_EQ(clock.tick().monotonic_ns, std::uint64_t{1'030'000'000});
}

TEST(clock_reports_zero_drift_when_rate_matches) {
  AudioClock clock(16000);
  clock.on_frames(16000, 5'000'000'000);
  const auto report = clock.drift(6'000'000'000);
  CHECK_EQ(report.expected_samples, std::int64_t{16000});
  CHECK_EQ(report.actual_samples, std::int64_t{16000});
  CHECK_EQ(report.sample_drift, std::int64_t{0});
  CHECK(!report.exceeds);
}

TEST(clock_detects_lag_and_lead) {
  AudioClock lagging(16000);
  lagging.on_frames(15900, 0);
  const auto lag = lagging.drift(1'000'000'000, 1000.0);
  CHECK_EQ(lag.sample_drift, std::int64_t{100});
  CHECK(lag.ppm > 6000.0);
  CHECK(lag.exceeds);

  AudioClock leading(16000);
  leading.on_frames(16100, 0);
  const auto lead = leading.drift(1'000'000'000, 1000.0);
  CHECK_EQ(lead.sample_drift, std::int64_t{-100});
  CHECK(lead.exceeds);
}

TEST(clock_reset_clears_cursor) {
  AudioClock clock(48000);
  clock.on_frames(960, 10);
  clock.reset();
  CHECK_EQ(clock.tick().total_samples, std::uint64_t{0});
  CHECK_EQ(clock.tick().monotonic_ns, std::uint64_t{0});
}

TEST(timestamp_serialises_as_decimal_string) {
  CHECK_EQ(ns_to_string(1234567890123ULL), std::string{"1234567890123"});
}

int main() { return diis::test::run_all(); }
