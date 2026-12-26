#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "aec_observation.h"
#include "aec_provider.h"

namespace diis::audio {

// Route B (PipeWire module-echo-cancel) POC adapter — P6-V4, issue #73.
//
// Implements the frozen AECProvider contract (schemas/diis-v0.3.schema.ts:67-72)
// on top of the system PipeWire module `libpipewire-module-echo-cancel.so`
// (loaded at runtime inside the POC window, unloaded afterwards; zero new
// dependencies, no persistent system configuration changes). The DSP runs in
// the PipeWire graph: DIIS plays the reference into the module's virtual sink
// and reads the cleaned stream from its virtual source. This adapter therefore
// owns only the runtime provider lifecycle and the conservative observation
// estimate; `process(capture)` receives the already-cleaned capture stream and
// returns it unchanged with an AecObservation.
//
// Structural limitation (OQ-07 original note, docs/22 §AECProvider route B):
// module-echo-cancel performs echo cancellation inside the PipeWire graph and
// exposes no convergence/VAD state to clients. `health` is an *estimate*:
//  - module missing / load failed -> UNAVAILABLE (direct fact, not estimated);
//  - loaded, first reference attached, inside the convergence estimation
//    window -> ADAPTING (estimated); near_end is reported UNKNOWN inside the
//    window per docs/22;
//  - window elapsed (>= estimated_min_converged_frames) and the residual echo
//    energy criterion on reference-active, non-near-end frames is satisfied
//    (average cleaned residual <= max_residual_echo_dbfs) -> CONVERGED
//    (estimated);
//  - convergence timeout (docs/05 "收敛 10 s 否则 DEGRADED"), or a converged
//    stream whose rolling residual energy exceeds degraded_residual_echo_dbfs
//    -> DEGRADED (estimated, latched until reset);
//  - reset(reason): returns to ADAPTING (estimated), advances reverse_generation
//    so pre-reset evidence is rejected by the frozen gate, and discards frames
//    from older reference generations.
//
// `health_is_estimated()` is true for every estimate-derived state and
// `health_label()` spells the wire value with the required "(estimated)"
// suffix; UNAVAILABLE carries no suffix because load failure is directly
// observed. Reports/UI must never present the route B estimate as an engine
// internal state.
//
// `near_end` is single-source energy detection on the cleaned stream (dual
// threshold hysteresis, same provisional defaults as route A). The module
// exposes no VAD, so there is no dual-source fusion. `reference_gap` is always
// false here; the V2 ReferenceGapDetector/composition layer stitches it in.
//
// The real module is controlled through `PwEchoCancelControl` (production:
// `pactl load-module module-echo-cancel ...` / `pactl unload-module <id>`,
// which maps to the same PipeWire module; unit tests inject a fake control).
// Module lifecycle is not part of the frozen AECProvider interface: callers
// call `load()` before processing and `unload()` afterwards.

struct PwEchoCancelLoadRequest {
  // Virtual source/sink created by module-echo-cancel (stable node names).
  std::string source_name{"diis-ec-source"};
  std::string sink_name{"diis-ec-sink"};
  // Masters the module captures from / plays to. Empty lets the module use
  // the default source/sink (only in an approved persistent window; POC always
  // pins explicit masters).
  std::string source_master;
  std::string sink_master;
  std::string aec_method{"webrtc"};
  std::uint32_t rate = 48000;
  std::uint32_t channels = 2;
};

struct PwEchoCancelLoadResult {
  bool ok = false;
  std::string module_id;
  std::string error;
};

// Runtime module lifecycle seam (fake in E3 tests, pactl-backed in production).
class PwEchoCancelControl {
 public:
  virtual ~PwEchoCancelControl() = default;
  virtual bool module_binary_present() const = 0;
  virtual PwEchoCancelLoadResult load(const PwEchoCancelLoadRequest& request) = 0;
  virtual bool unload(const std::string& module_id, std::string* error = nullptr) = 0;
};

// Production control: invokes `pactl` (already present on the target machine,
// no new library dependency). No shell is involved; arguments are passed
// directly via execvp.
class PactlEchoCancelControl final : public PwEchoCancelControl {
 public:
  explicit PactlEchoCancelControl(std::string pactl_binary = "pactl");
  ~PactlEchoCancelControl() override = default;

  bool module_binary_present() const override;
  PwEchoCancelLoadResult load(const PwEchoCancelLoadRequest& request) override;
  bool unload(const std::string& module_id, std::string* error = nullptr) override;

 private:
  std::string pactl_binary_;
};

struct PwProbeAecConfig {
  // Runtime module load request used by load().
  PwEchoCancelLoadRequest module;

  // Energy detector on the cleaned capture stream (dBFS RMS, 10 ms frames).
  // Provisional defaults shared with route A; POC calibration (DEC-P6) freezes
  // them.
  double energy_enter_dbfs = -40.0;
  double energy_exit_dbfs = -50.0;

  // Reference activity (render RMS dBFS) used to distinguish ECHO_ONLY from
  // SILENCE when no near-end speech is present.
  double reference_active_dbfs = -45.0;
  std::uint64_t reference_active_hold_frames = 3;

  // Estimated health criteria. The module exposes no convergence state; these
  // thresholds only gate DIIS's conservative estimate. Defaults calibrated by
  // the P6-V4 POC (DEC-P6-002): the route B cleaned stream reached the
  // measured ERLE median-3 dB line at ~5.5 s, so the estimation window is 5 s
  // and the convergence timeout stays at the docs/05 10 s line.
  std::uint64_t estimated_min_converged_frames = 500;  // 5.0 s after attach
  std::uint64_t convergence_timeout_frames = 1000;     // 10 s docs/05 line
  std::uint64_t min_reference_active_frames = 20;      // estimate validity
  double max_residual_echo_dbfs = -45.0;               // converge threshold
  double degraded_residual_echo_dbfs = -35.0;          // degrade hysteresis
  std::uint64_t degrade_window_frames = 100;           // rolling window

  // Fault injection (CODING_STANDARDS §5): load failure seam for E3 tests.
  bool fail_load = false;
};

class PwProbeAecProvider final : public AECProvider {
 public:
  explicit PwProbeAecProvider(
      PwProbeAecConfig config = {},
      std::unique_ptr<PwEchoCancelControl> control =
          std::make_unique<PactlEchoCancelControl>());
  ~PwProbeAecProvider() override;

  PwProbeAecProvider(const PwProbeAecProvider&) = delete;
  PwProbeAecProvider& operator=(const PwProbeAecProvider&) = delete;

  // Configuration refusal: returns nullptr and fills *error for an invalid
  // configuration (thresholds without hysteresis, out-of-range values, zero
  // windows, timeout shorter than the convergence window).
  static std::unique_ptr<PwProbeAecProvider> create(
      const PwProbeAecConfig& config,
      std::unique_ptr<PwEchoCancelControl> control,
      std::string* error = nullptr);

  // AECProvider (schemas/diis-v0.3.schema.ts:67-72).
  const std::string& id() const override;
  void pushReference(const AecAudioFrame& frame) override;
  AecProcessResult process(const AecAudioFrame& capture) override;
  void reset(const std::string& reason) override;

  // Route B runtime lifecycle (not part of the frozen provider interface).
  PwEchoCancelLoadResult load();
  bool unload(std::string* error = nullptr);
  bool loaded() const;
  const std::string& module_id() const;

  // Observable adapter diagnostics (never reset except where documented).
  const PwProbeAecConfig& config() const;
  bool available() const;
  AecHealth health() const;
  // True for states derived by estimation (ADAPTING/CONVERGED/DEGRADED).
  bool health_is_estimated() const;
  // Wire value, with the mandatory "(estimated)" suffix for estimated states.
  std::string health_label() const;
  const char* health_basis() const;
  const char* near_end_source() const;
  std::int64_t reverse_generation() const;
  const std::string& last_error() const;
  const std::string& last_reset_reason() const;
  std::uint64_t processed_frames() const;
  std::uint64_t accepted_reference_frames() const;
  std::uint64_t stale_reference_frames() const;
  std::uint64_t rejected_frames() const;
  std::uint64_t reset_count() const;
  std::uint64_t load_count() const;
  std::uint64_t unload_count() const;
  bool reference_attached() const;
  double last_clean_rms_dbfs() const;
  double estimated_residual_dbfs() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace diis::audio
