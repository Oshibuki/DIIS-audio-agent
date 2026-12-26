#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "aec_observation.h"
#include "aec_provider.h"

namespace diis::audio {

// Route A (in-process WebRTC APM) AEC adapter — P6-V3, issue #72.
//
// Implements the frozen AECProvider contract (schemas/diis-v0.3.schema.ts:67-72)
// on top of libwebrtc-audio-processing-1 (pinned source build v1.3, AEC3 echo
// canceller + built-in VAD). Frame geometry is the project 10 ms geometry:
// 48 kHz / 2 ch / 480 samples / 1920 B s16le (core/constants.h). Frames that do
// not match are rejected and counted, never handed to APM.
//
// Health mapping (docs/22 §AECProvider route A, docs/05 AEC state machine):
//  - APM creation/initialization failure -> UNAVAILABLE (every process result
//    passes the capture through with health UNAVAILABLE, near_end UNKNOWN);
//  - before any frame -> UNAVAILABLE; first frame (or reference attach) ->
//    ADAPTING;
//  - convergence: >= min_converged_frames processed frames AND APM-reported
//    ERLE >= min_erle_db -> CONVERGED;
//  - degradation: non-converging stream reaches convergence_timeout_frames
//    (default 1000 = 10 s, docs/05 "收敛 10 s 否则 DEGRADED"), or APM reports a
//    divergent filter fraction / residual echo likelihood above threshold ->
//    DEGRADED (latched until reset);
//  - reset(reason): returns to ADAPTING, reinitializes APM state, advances
//    reverse_generation so pre-reset evidence is invalidated (the frozen gate
//    then fails closed with REVERSE_GENERATION_MISMATCH) and drops reference
//    frames from older generations.
//
// Near-end dual-source fusion (docs/22 §采集侧与 AecObservation 生产):
//  - source 1: APM built-in VAD (`voice_detected` statistic);
//  - source 2: cleaned-output energy detector with dual-threshold hysteresis
//    (enter/exit dBFS);
//  - both agree and active -> NEAR_END; both agree and inactive -> ECHO_ONLY
//    when the reference stream was recently active, otherwise SILENCE;
//  - sources disagree -> UNKNOWN (conservative).
//
// `AecObservation.reference_gap` is always false here: reference-gap detection
// belongs to the V2 ReferenceGapDetector/composition layer (aec_reference_gap.h)
// which owns the reference stream and stitches its verdict into the observation.
//
// Threading: like WebRTC APM itself, pushReference/process/reset are expected to
// be called from one AEC loop thread (the reference tee queue decouples the
// sink write-out thread from that loop).
//
// Calibration note (docs/22, CODING_STANDARDS §8): the energy thresholds are
// provisional defaults until the POC calibration freezes them (DEC-P6); they are
// exposed in this config struct so calibration and tests never hardcode DSP
// constants in the adapter body.
struct ApmAecConfig {
  // Energy detector on the cleaned capture stream (dBFS RMS, 10 ms frames).
  // Defaults: enter at -40 dBFS, exit at -50 dBFS (10 dB hysteresis).
  double energy_enter_dbfs = -40.0;
  double energy_exit_dbfs = -50.0;

  // Reference activity (render RMS dBFS) used to distinguish ECHO_ONLY from
  // SILENCE when no near-end speech is present. A reference frame at or above
  // this level keeps "reference active" for reference_active_hold_frames
  // capture frames.
  double reference_active_dbfs = -45.0;
  std::uint64_t reference_active_hold_frames = 3;

  // Convergence / degradation criteria (docs/05 AEC machine).
  std::uint64_t min_converged_frames = 50;
  double min_erle_db = 3.0;
  std::uint64_t convergence_timeout_frames = 1000;  // 10 s at 10 ms frames
  double max_divergent_filter_fraction = 0.5;
  double max_residual_echo_likelihood = 0.9;

  // Fault injection (CODING_STANDARDS §5): trigger point = APM create/init.
  // Test-only; production callers leave it false.
  bool fail_apm_init = false;
};

class ApmAecProvider final : public AECProvider {
 public:
  ApmAecProvider();
  explicit ApmAecProvider(ApmAecConfig config);
  ~ApmAecProvider() override;

  ApmAecProvider(const ApmAecProvider&) = delete;
  ApmAecProvider& operator=(const ApmAecProvider&) = delete;

  // Startup/config refusal: returns nullptr and fills *error for an invalid
  // configuration (thresholds without hysteresis, out-of-range values, timeout
  // shorter than the convergence window). An APM internal initialization
  // failure is a runtime state instead: the provider still exists, reports
  // available() == false and health UNAVAILABLE on every observation.
  static std::unique_ptr<ApmAecProvider> create(const ApmAecConfig& config,
                                                std::string* error = nullptr);

  // AECProvider (schemas/diis-v0.3.schema.ts:67-72).
  const std::string& id() const override;
  void pushReference(const AecAudioFrame& frame) override;
  AecProcessResult process(const AecAudioFrame& capture) override;
  void reset(const std::string& reason) override;

  // Observable adapter diagnostics (never reset except where documented).
  const ApmAecConfig& config() const;
  bool available() const;
  AecHealth health() const;
  std::int64_t reverse_generation() const;
  const std::string& last_error() const;
  const std::string& last_reset_reason() const;
  std::uint64_t processed_frames() const;
  std::uint64_t accepted_reference_frames() const;
  std::uint64_t stale_reference_frames() const;
  std::uint64_t rejected_frames() const;
  std::uint64_t reset_count() const;
  double last_erle_db() const;
  double last_clean_rms_dbfs() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace diis::audio
