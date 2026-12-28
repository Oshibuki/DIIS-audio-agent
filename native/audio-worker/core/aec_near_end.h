#pragma once

#include <cstddef>
#include <cstdint>

#include "aec_observation.h"
#include "aec_provider.h"

namespace diis::audio {

// Capture-side near-end detection (P6-V7, issue #76; docs/22 §采集侧与
// AecObservation 生产).
//
// Source 2 (shared by both engine routes): energy detection on the cleaned
// capture stream — 10 ms frame RMS with dual-threshold hysteresis. The default
// thresholds match the route A adapter provisional defaults (-40 dBFS enter /
// -50 dBFS exit) until POC calibration freezes them (DEC-P6).
struct NearEndConfig {
  double energy_enter_dbfs = -40.0;
  double energy_exit_dbfs = -50.0;
  std::int64_t frame_duration_ms = 10;
};

// RMS level of little-endian S16LE PCM in dBFS. Empty/invalid input returns the
// -120.0 dBFS floor.
double pcm_rms_dbfs(const std::uint8_t* pcm, std::size_t bytes);

class EnergyNearEndDetector {
 public:
  explicit EnergyNearEndDetector(NearEndConfig config = {});

  // Feed one cleaned capture frame (10 ms geometry). Returns the hysteresis
  // state after this frame (true = near-end energy active).
  bool update(const AecAudioFrame& cleaned);
  bool update_pcm(const std::uint8_t* pcm, std::size_t bytes);

  bool active() const { return active_; }
  double last_rms_dbfs() const { return last_rms_dbfs_; }
  std::uint64_t frames() const { return frames_; }
  const NearEndConfig& config() const { return config_; }

 private:
  NearEndConfig config_;
  bool active_ = false;
  double last_rms_dbfs_ = -120.0;
  std::uint64_t frames_ = 0;
};

// Dual-source fusion at the capture-side assembly layer (docs/22):
//  - `engine_near_end`: the AEC provider's verdict (route A: APM built-in VAD
//    already fused with energy; route B: energy + estimation window; Fake:
//    injected observation).
//  - `energy_active`: the capture-side energy detector on the cleaned stream.
// Conservative rules: UNKNOWN is never promoted; disagreement is UNKNOWN;
// agreement preserves the provider verdict (NEAR_END / ECHO_ONLY / SILENCE).
NearEnd fuseNearEnd(NearEnd engine_near_end, bool energy_active);

// Route B single-source fusion helper: energy only, gated by the convergence
// estimation window (inside the window the verdict is honestly UNKNOWN).
NearEnd energyOnlyNearEnd(bool energy_active, bool reference_active,
                          bool estimation_window_open);

}  // namespace diis::audio
