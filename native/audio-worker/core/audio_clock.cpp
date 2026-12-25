#include "audio_clock.h"

#include <cmath>

namespace diis::audio {

std::string ns_to_string(std::uint64_t ns) { return std::to_string(ns); }

AudioClock::AudioClock(std::uint32_t sample_rate) : sample_rate_(sample_rate) {}

void AudioClock::on_frames(std::uint32_t frames, std::uint64_t monotonic_ns) {
  if (!started_) {
    start_ns_ = monotonic_ns;
    started_ = true;
  }
  total_samples_ += frames;
  last_ns_ = monotonic_ns;
}

ClockTick AudioClock::tick() const { return ClockTick{total_samples_, last_ns_}; }

DriftReport AudioClock::drift(std::uint64_t now_ns, double threshold_ppm) const {
  DriftReport report;
  if (!started_ || now_ns <= start_ns_) {
    report.actual_samples = static_cast<std::int64_t>(total_samples_);
    return report;
  }
  const long double expected_rate =
      static_cast<long double>(now_ns - start_ns_) * sample_rate_ / 1e9L;
  const auto expected = static_cast<std::int64_t>(expected_rate);
  report.expected_samples = expected;
  report.actual_samples = static_cast<std::int64_t>(total_samples_);
  report.sample_drift = expected - report.actual_samples;
  if (expected > 0) {
    report.ppm = static_cast<double>(report.sample_drift) / static_cast<double>(expected) * 1e6;
  }
  report.exceeds = std::abs(report.ppm) > threshold_ppm;
  return report;
}

void AudioClock::reset() {
  total_samples_ = 0;
  start_ns_ = 0;
  last_ns_ = 0;
  started_ = false;
}

}  // namespace diis::audio
