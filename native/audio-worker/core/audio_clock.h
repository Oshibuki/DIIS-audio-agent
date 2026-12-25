#pragma once

#include <cstdint>
#include <string>

namespace diis::audio {

// Timestamps travel as decimal strings on the control plane (ADR-008).
std::string ns_to_string(std::uint64_t ns);

struct ClockTick {
  std::uint64_t total_samples = 0;
  std::uint64_t monotonic_ns = 0;
};

struct DriftReport {
  std::int64_t expected_samples = 0;
  std::int64_t actual_samples = 0;
  std::int64_t sample_drift = 0;  // expected - actual; >0 means producer is behind
  double ppm = 0.0;
  bool exceeds = false;
};

// Derives a monotonic sample cursor from delivered frames and compares it with
// the wall-clock rate to surface drift (TEST-AUD-006 observability).
class AudioClock {
 public:
  explicit AudioClock(std::uint32_t sample_rate);

  void on_frames(std::uint32_t frames, std::uint64_t monotonic_ns);
  ClockTick tick() const;
  DriftReport drift(std::uint64_t now_ns, double threshold_ppm = 1000.0) const;
  void reset();

 private:
  std::uint32_t sample_rate_;
  std::uint64_t total_samples_ = 0;
  std::uint64_t start_ns_ = 0;
  std::uint64_t last_ns_ = 0;
  bool started_ = false;
};

}  // namespace diis::audio
