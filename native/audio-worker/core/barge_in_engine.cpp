#include "barge_in_engine.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace diis::audio {

BargeInEngine::BargeInEngine(AECProvider& provider, AecReferenceTap& tap,
                             BargeInEngineConfig config)
    : provider_(provider),
      tap_(tap),
      config_(config),
      gap_(config_.gap),
      energy_(config_.near_end),
      reference_generation_(
          static_cast<std::int64_t>(tap_.reference_generation())) {}

void BargeInEngine::beginPlayback(std::uint64_t now_ns) {
  playing_ = true;
  auto_stop_issued_ = false;
  near_end_duration_ms_ = 0;
  state_machine_.onPlaybackStarted(now_ns);
}

void BargeInEngine::onExplicitStopAccepted(std::uint64_t now_ns) {
  playing_ = false;
  if (state_machine_.state() != BargeInState::Silent) ++explicit_stops_;
  state_machine_.onStopAccepted(now_ns);
}

bool BargeInEngine::onPhysicalSilence(std::uint64_t now_ns) {
  const bool changed = state_machine_.onPhysicalSilence(now_ns);
  if (changed) {
    ++physical_silences_;
    last_physical_silence_ns_ = now_ns;
  }
  return changed;
}

void BargeInEngine::resetAec(const std::string& reason, std::uint64_t now_ns) {
  provider_.reset(reason);
  gap_.on_aec_reset();
  const auto playback_gen = static_cast<std::int64_t>(tap_.reference_generation());
  reference_generation_ = std::max(reference_generation_, playback_gen) + 1;
  reference_ready_ = false;
  near_end_duration_ms_ = 0;
  // docs/05 AEC machine: reset -> ADAPTING; Barge-in machine responds to the
  // non-converged precondition (CANDIDATE -> ARMED -> DISARMED, ARMED -> DISARMED).
  state_machine_.onAecState(AecHealth::Adapting, false, true, now_ns);
}

void BargeInEngine::setPlaybackIdle(bool idle) { gap_.set_playback_idle(idle); }

void BargeInEngine::setStopAction(StopAction action) {
  stop_action_ = std::move(action);
}

BargeInFrameResult BargeInEngine::processCapture(const AecAudioFrame& capture,
                                                 std::uint64_t now_ns) {
  BargeInFrameResult out;
  out.state_before = state_machine_.state();

  // 1) Reference generation sync + drain the write-out tee into the AEC.
  const bool gen_switched = tap_.sync_generation();
  const auto playback_gen = static_cast<std::int64_t>(tap_.reference_generation());
  if (playback_gen > reference_generation_) reference_generation_ = playback_gen;
  if (gen_switched) reference_ready_ = false;

  ReferenceFrame ref{};
  while (tap_.pop(ref)) {
    reference_scratch_.header = ref.header;
    reference_scratch_.payload.resize(ref.header.payload_bytes);
    if (ref.header.payload_bytes > 0) {
      std::memcpy(reference_scratch_.payload.data(), ref.pcm.data(),
                  ref.header.payload_bytes);
    }
    provider_.pushReference(reference_scratch_);
    gap_.on_reference_written(ref);
    ++out.reference_frames_pushed;
    ++reference_frames_forwarded_;
    if (ref.header.generation >= static_cast<std::uint64_t>(reference_generation_)) {
      reference_generation_ = static_cast<std::int64_t>(ref.header.generation);
      reference_ready_ = true;
    }
  }

  // 2) Gap sampling clock + AEC process.
  gap_.on_capture(capture.header, capture.header.generation);
  AecProcessResult processed = provider_.process(capture);

  // 3) Capture-side energy detection on the cleaned stream + conservative
  //    dual-source fusion with the provider verdict.
  const bool energy_active = energy_.update(processed.cleaned);
  const NearEnd near_end = fuseNearEnd(processed.observation.near_end, energy_active);

  // 4) Full five-field AecObservation production.
  if (near_end == NearEnd::NearEnd) {
    near_end_duration_ms_ += config_.frame_duration_ms;
  } else {
    near_end_duration_ms_ = 0;
  }
  const bool reference_gap = gap_.reference_gap() || !reference_ready_;
  AecObservation observation;
  observation.health = processed.observation.health;
  observation.near_end = near_end;
  observation.reference_gap = reference_gap;
  observation.reverse_generation = reference_generation_;
  observation.near_end_duration_ms = near_end_duration_ms_;
  last_observation_ = observation;
  out.observation = observation;
  out.cleaned = std::move(processed.cleaned);

  // 5) Gate + docs/05 state machine.
  BargeInContext ctx;
  ctx.playing = playing_;
  ctx.reference_generation = reference_generation_;
  ctx.min_duration_ms = config_.min_duration_ms;
  const BargeInDecision decision = decideBargeIn(observation, ctx);
  last_decision_ = decision;
  out.decision = decision;

  state_machine_.onAecState(observation.health, reference_ready_,
                            observation.reference_gap, now_ns);
  const BargeInState after_aec = state_machine_.state();
  if (after_aec == BargeInState::Armed || after_aec == BargeInState::Candidate) {
    switch (decision.reason) {
      case BargeInReason::Ok:
        // The first frame reaching min_duration_ms may still be ARMED (duration
        // accumulated below the threshold); enter CANDIDATE then STOPPING so
        // the state machine never jumps over an edge.
        state_machine_.onNearEnd(now_ns);
        if (!auto_stop_issued_ && state_machine_.onGateOk(now_ns)) {
          playing_ = false;
          auto_stop_issued_ = true;
          ++auto_stops_;
          last_auto_stop_ns_ = now_ns;
          out.auto_stop_triggered = true;
          if (stop_action_) stop_action_(now_ns);
        }
        break;
      case BargeInReason::TooShort:
        state_machine_.onNearEnd(now_ns);
        break;
      case BargeInReason::NoNearEnd:
      case BargeInReason::NearEndUnknown:
      case BargeInReason::ReferenceGap:
      case BargeInReason::ReverseGenerationMismatch:
      case BargeInReason::AecNotConverged:
        state_machine_.onEvidenceLost(now_ns);
        break;
      case BargeInReason::AecUnavailable:
      case BargeInReason::NotPlaying:
        // onAecState() above already disarmed on UNAVAILABLE; NOT_PLAYING has
        // no active session to move.
        break;
    }
  }
  state_machine_.tick(now_ns);
  out.state_after = state_machine_.state();
  ++frames_processed_;
  return out;
}

BargeInEngineSnapshot BargeInEngine::snapshot() const {
  BargeInEngineSnapshot snap;
  snap.state = state_machine_.state();
  snap.playing = playing_;
  snap.observation = last_observation_;
  snap.decision = last_decision_;
  snap.reference_ready = reference_ready_;
  snap.reference_generation = reference_generation_;
  snap.frames_processed = frames_processed_;
  snap.auto_stops = auto_stops_;
  snap.explicit_stops = explicit_stops_;
  snap.physical_silences = physical_silences_;
  snap.candidate_timeout_warnings = state_machine_.timeout_warnings();
  snap.rejected_transitions = state_machine_.rejected_attempts();
  snap.reference_frames_forwarded = reference_frames_forwarded_;
  snap.transition_count = state_machine_.transition_count();
  snap.last_auto_stop_ns = last_auto_stop_ns_;
  snap.last_physical_silence_ns = last_physical_silence_ns_;
  snap.energy_rms_dbfs = energy_.last_rms_dbfs();
  snap.energy_active = energy_.active();
  snap.gap = gap_.reference_gap();
  snap.gap_episodes = gap_.gap_episodes();
  return snap;
}

}  // namespace diis::audio
