#include "loopback_silence_monitor.h"

#include <algorithm>
#include <cmath>

// External-loopback instrument per DEC-P6-005 revision 2 and
// evidence/p6/brg-e4-freeze.json: Hann-windowed Goertzel at the registered
// 4 kHz playback probe, silence threshold -54.0 dBFS / 50 ms hold, tone-present
// -52.0 dBFS (the tone-present check lives in the caller/harness).
namespace diis::audio {
namespace {

constexpr double kFloorDbfs = -120.0;
constexpr double kPi = 3.14159265358979323846;

}  // namespace

double tone_band_dbfs(const std::uint8_t* pcm, std::size_t bytes,
                      std::uint32_t sample_rate, std::uint16_t channels,
                      double probe_hz) {
  if (pcm == nullptr || bytes < 2 || channels == 0 || sample_rate == 0 ||
      !(probe_hz > 0.0) || !std::isfinite(probe_hz)) {
    return kFloorDbfs;
  }
  const std::size_t frame_bytes = static_cast<std::size_t>(channels) * 2;
  const std::size_t samples = bytes / frame_bytes;
  if (samples == 0) return kFloorDbfs;

  // Hann window suppresses leakage of the ambient low-frequency floor into the
  // probe bin; keep the coherent gain normalised so a full-scale sine at
  // probe_hz reads 0 dBFS.
  const double w_theta = 2.0 * kPi * probe_hz / static_cast<double>(sample_rate);
  const double coeff = 2.0 * std::cos(w_theta);
  double s1 = 0.0;
  double s2 = 0.0;
  double window_sum = 0.0;
  for (std::size_t i = 0; i < samples; ++i) {
    const auto lo = static_cast<std::uint16_t>(pcm[i * frame_bytes]) |
                    (static_cast<std::uint16_t>(pcm[i * frame_bytes + 1]) << 8);
    const double x = static_cast<std::int16_t>(lo);
    const double win =
        samples == 1 ? 1.0
                     : 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) /
                                            static_cast<double>(samples - 1));
    window_sum += win;
    const double s0 = x * win + coeff * s1 - s2;
    s2 = s1;
    s1 = s0;
  }
  const double power = std::max(s1 * s1 + s2 * s2 - coeff * s1 * s2, 0.0);
  const double mean_window = window_sum / static_cast<double>(samples);
  if (power <= 0.0 || mean_window <= 0.0) return kFloorDbfs;
  const double amplitude = 2.0 * std::sqrt(power) /
                           (static_cast<double>(samples) * mean_window);
  const double dbfs = 20.0 * std::log10(amplitude / 32768.0);
  return std::max(dbfs, kFloorDbfs);
}

LoopbackSilenceMonitor::LoopbackSilenceMonitor(LoopbackSilenceConfig config)
    : config_(config) {
  if (config_.hold_frames == 0) config_.hold_frames = 1;
}

void LoopbackSilenceMonitor::arm(std::uint64_t accepted_ns) {
  if (armed_) return;
  armed_ = true;
  accepted_ns_ = accepted_ns;
}

bool LoopbackSilenceMonitor::feed(std::uint64_t frame_ts_ns, double tone_dbfs,
                                  bool discontinuity) {
  if (!armed_ || confirmed_) return confirmed_;
  if (discontinuity) {
    if (quiet_frames_ > 0) ++breaks_;
    quiet_frames_ = 0;
    return false;
  }
  if (tone_dbfs < config_.threshold_dbfs) {
    if (quiet_frames_ == 0) onset_ns_ = frame_ts_ns;
    ++quiet_frames_;
    if (quiet_frames_ >= config_.hold_frames) {
      confirmed_ = true;
      confirmed_ns_ = frame_ts_ns;
      return true;
    }
    return false;
  }
  if (quiet_frames_ > 0) ++breaks_;
  quiet_frames_ = 0;
  return false;
}

}  // namespace diis::audio
