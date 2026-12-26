#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "aec_decision.h"
#include "aec_near_end.h"
#include "aec_observation.h"
#include "aec_provider.h"
#include "aec_reference_gap.h"
#include "aec_reference_tap.h"
#include "barge_in_state_machine.h"

namespace diis::audio {

struct BargeInEngineConfig {
  // docs/04 frozen config bargein.min_near_end_ms = 150.
  std::int64_t min_duration_ms = 150;
  std::int64_t frame_duration_ms = 10;
  ReferenceGapConfig gap;
  NearEndConfig near_end;
};

// Per-frame result returned by processCapture().
struct BargeInFrameResult {
  AecAudioFrame cleaned;
  AecObservation observation;   // five fields produced by this layer
  BargeInDecision decision;     // decideBargeIn(observation, ctx)
  BargeInState state_before = BargeInState::Disarmed;
  BargeInState state_after = BargeInState::Disarmed;
  bool auto_stop_triggered = false;  // gate OK -> stop action invoked
  std::uint64_t reference_frames_pushed = 0;  // refs drained from tee this cycle
};

struct BargeInEngineSnapshot {
  BargeInState state = BargeInState::Disarmed;
  bool playing = false;
  AecObservation observation{};
  BargeInDecision decision{};
  bool reference_ready = false;
  std::int64_t reference_generation = 0;
  std::uint64_t frames_processed = 0;
  std::uint64_t auto_stops = 0;
  std::uint64_t explicit_stops = 0;
  std::uint64_t physical_silences = 0;
  std::uint64_t candidate_timeout_warnings = 0;
  std::uint64_t rejected_transitions = 0;
  std::uint64_t reference_frames_forwarded = 0;
  std::uint64_t aec_resets = 0;
  std::uint64_t aec_reset_rate_limited = 0;
  std::uint64_t transition_count = 0;
  std::uint64_t last_auto_stop_ns = 0;
  std::uint64_t last_physical_silence_ns = 0;
  double energy_rms_dbfs = -120.0;
  bool energy_active = false;
  bool gap = false;
  std::uint64_t gap_episodes = 0;
};

// Engine-agnostic Protected Barge-in composition layer (P6-V7, issue #76;
// docs/22 §采集侧与 AecObservation 生产 + §门控与状态机).
//
// Holds one AECProvider (route A APM / route B probe / Fake), the V2 reference
// tee + ReferenceGapDetector and the docs/05 Barge-in state machine. For each
// 10 ms capture frame it:
//  1. drains the reference tee (pushReference + reference gap accounting) and
//     tracks the current reference generation (reused playback generation,
//     advanced by AEC reset);
//  2. runs the capture-side energy near-end detector on the cleaned stream and
//     fuses it with the provider's near-end verdict (conservative: disagreement
//     or provider UNKNOWN is UNKNOWN);
//  3. produces all five AecObservation fields — `health` (provider),
//     `near_end` (fused), `reference_gap` (gap detector, reference not ready,
//     or a pending rate-limited gap-recovery reset), `reverse_generation`
//     (the provider's own evidence generation, never overwritten with the
//     engine's current generation), and `near_end_duration_ms` (contiguous
//     NEAR_END frames * frame_duration_ms);
//  4. when a raised reference gap clears, performs the docs/22/23 recovery
//     reset (`provider.reset` + generation+1, <=3 resets/min); a rate-limited
//     recovery keeps evidence suppressed until the window allows the reset;
//  5. calls decideBargeIn(obs, ctx) with `ctx.reference_generation` = the
//     engine's current reference generation (so stale provider evidence fails
//     closed with REVERSE_GENERATION_MISMATCH) and advances the docs/05 state
//     machine:
//     DISARMED -> ARMED (playing + AEC converged + reference ready + no gap),
//     ARMED -> CANDIDATE (near_end), CANDIDATE -> STOPPING (gate_ok), and
//     STOPPING -> SILENT (physical_silence). Protection failures (AEC
//     unavailable/degraded, reference gap, unknown near-end, stale generation,
//     too short) never auto stop; explicit stop acceptance always reaches SILENT.
//
// PipeWire-free and WebRTC-free: CI drives it with FakeAecProvider and the E3
// P5/V2/V5/V6 components; the real AEC adapter plugs into the same seam.
class BargeInEngine {
 public:
  using StopAction = std::function<void(std::uint64_t now_ns)>;

  BargeInEngine(AECProvider& provider, AecReferenceTap& tap,
                BargeInEngineConfig config = {});

  BargeInEngine(const BargeInEngine&) = delete;
  BargeInEngine& operator=(const BargeInEngine&) = delete;

  // --- session / control inputs ---
  // New playback session started (docs/05 DISARMED->ARMED requires
  // playback_started & aec_converged; convergence is observed on capture frames).
  void beginPlayback(std::uint64_t now_ns);
  // Explicit stop accepted (docs/05: stop accepted 直接视为 SILENT; always
  // effective, idempotent on repeat).
  void onExplicitStopAccepted(std::uint64_t now_ns);
  // Physical silence observed after STOPPING (docs/05 STOPPING->SILENT).
  bool onPhysicalSilence(std::uint64_t now_ns);
  // AEC reset (device_change / reference gap recovery): provider.reset() and
  // reference_generation += 1 so pre-reset evidence is stale (TEST-BRG-006).
  // Rate limited per docs/05 (max 3 resets per minute); a refused reset leaves
  // the provider untouched and is counted in snapshot().aec_reset_rate_limited.
  void resetAec(const std::string& reason, std::uint64_t now_ns);
  // Forward expected idle windows to the gap detector (EOS / startup zeros).
  void setPlaybackIdle(bool idle);

  // Auto-stop hook invoked once when the gate returns OK and the state machine
  // accepts CANDIDATE->STOPPING. The composition wires this to
  // PlaybackController::explicit_stop() / PlaybackControl::accept_stop() /
  // PlaybackDrainGate::trigger().
  void setStopAction(StopAction action);

  // One 10 ms capture frame. See class comment for the pipeline steps.
  BargeInFrameResult processCapture(const AecAudioFrame& capture, std::uint64_t now_ns);

  // --- observability ---
  const AECProvider& provider() const { return provider_; }
  const BargeInStateMachine& stateMachine() const { return state_machine_; }
  const ReferenceGapDetector& gapDetector() const { return gap_; }
  const EnergyNearEndDetector& energyDetector() const { return energy_; }
  BargeInState state() const { return state_machine_.state(); }
  bool playing() const { return playing_; }
  std::int64_t referenceGeneration() const { return reference_generation_; }
  bool referenceReady() const { return reference_ready_; }
  const AecObservation& lastObservation() const { return last_observation_; }
  const BargeInDecision& lastDecision() const { return last_decision_; }
  BargeInEngineSnapshot snapshot() const;
  const std::vector<BargeInTransition>& transitions() const {
    return state_machine_.transitions();
  }
  std::vector<BargeInTransition> drainTransitions() {
    return state_machine_.drainTransitions();
  }

 private:
  AECProvider& provider_;
  AecReferenceTap& tap_;
  BargeInEngineConfig config_;
  ReferenceGapDetector gap_;
  EnergyNearEndDetector energy_;
  BargeInStateMachine state_machine_;
  StopAction stop_action_;

  bool resetAvailable(std::uint64_t now_ns) const;
  bool tryResetAec(const std::string& reason, std::uint64_t now_ns);

  bool playing_ = false;
  bool auto_stop_issued_ = false;
  bool reference_ready_ = false;
  bool reference_ready_ever_ = false;
  bool detector_gap_active_ = false;
  bool gap_recovery_pending_ = false;
  bool reset_reference_hold_ = false;
  std::int64_t reference_generation_ = 0;
  std::int64_t near_end_duration_ms_ = 0;
  static constexpr std::size_t kMaxResetsPerMinute = 3;
  static constexpr std::uint64_t kResetWindowNs = 60'000'000'000ULL;
  std::array<std::uint64_t, kMaxResetsPerMinute> reset_history_{};
  std::size_t reset_history_count_ = 0;
  std::size_t reset_history_next_ = 0;
  std::uint64_t aec_resets_ = 0;
  std::uint64_t aec_reset_rate_limited_ = 0;
  // Preallocated seam frame reused for every reference pop (no per-frame
  // payload allocation on the AEC loop).
  AecAudioFrame reference_scratch_;
  AecObservation last_observation_{};
  BargeInDecision last_decision_{};
  std::uint64_t frames_processed_ = 0;
  std::uint64_t auto_stops_ = 0;
  std::uint64_t explicit_stops_ = 0;
  std::uint64_t physical_silences_ = 0;
  std::uint64_t reference_frames_forwarded_ = 0;
  std::uint64_t last_auto_stop_ns_ = 0;
  std::uint64_t last_physical_silence_ns_ = 0;
};

}  // namespace diis::audio
