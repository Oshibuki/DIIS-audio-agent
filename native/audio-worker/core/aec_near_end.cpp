#include "aec_near_end.h"

#include <cmath>

namespace diis::audio {

double pcm_rms_dbfs(const std::uint8_t* pcm, std::size_t bytes) {
  if (pcm == nullptr || bytes < 2) return -120.0;
  const std::size_t samples = bytes / 2;
  double sum = 0.0;
  for (std::size_t i = 0; i < samples; ++i) {
    const std::uint16_t bits =
        static_cast<std::uint16_t>(pcm[i * 2]) |
        static_cast<std::uint16_t>(static_cast<std::uint16_t>(pcm[i * 2 + 1]) << 8);
    const double v = static_cast<double>(static_cast<std::int16_t>(bits)) / 32768.0;
    sum += v * v;
  }
  return 10.0 * std::log10(sum / static_cast<double>(samples) + 1e-12);
}

EnergyNearEndDetector::EnergyNearEndDetector(NearEndConfig config)
    : config_(config) {}

bool EnergyNearEndDetector::update(const AecAudioFrame& cleaned) {
  return update_pcm(cleaned.payload.data(), cleaned.payload.size());
}

bool EnergyNearEndDetector::update_pcm(const std::uint8_t* pcm, std::size_t bytes) {
  ++frames_;
  last_rms_dbfs_ = pcm_rms_dbfs(pcm, bytes);
  if (!active_) {
    if (last_rms_dbfs_ >= config_.energy_enter_dbfs) active_ = true;
  } else if (last_rms_dbfs_ <= config_.energy_exit_dbfs) {
    active_ = false;
  }
  return active_;
}

NearEnd fuseNearEnd(NearEnd engine_near_end, bool energy_active) {
  switch (engine_near_end) {
    case NearEnd::Unknown:
      return NearEnd::Unknown;
    case NearEnd::NearEnd:
      return energy_active ? NearEnd::NearEnd : NearEnd::Unknown;
    case NearEnd::EchoOnly:
    case NearEnd::Silence:
      return energy_active ? NearEnd::Unknown : engine_near_end;
  }
  return NearEnd::Unknown;
}

NearEnd energyOnlyNearEnd(bool energy_active, bool reference_active,
                          bool estimation_window_open) {
  if (!estimation_window_open) return NearEnd::Unknown;
  if (energy_active) return NearEnd::NearEnd;
  return reference_active ? NearEnd::EchoOnly : NearEnd::Silence;
}

}  // namespace diis::audio
