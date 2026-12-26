// Issue #72 (P6-V3) CI unit tests — in-process WebRTC APM adapter (route A).
//
// Public behavior only:
//  - freezes the AECProvider contract (id/pushReference/process/reset) at the
//    48 kHz / 2 ch / 480 samples / 1920 B 10 ms frame geometry;
//  - config/startup refusal and health mapping (init failure -> UNAVAILABLE,
//    first frame -> ADAPTING, converged -> CONVERGED, timeout/degrade ->
//    DEGRADED, reset -> ADAPTING with old-generation evidence invalidated);
//  - near-end dual-source fusion (APM VAD + energy) emits NEAR_END / ECHO_ONLY
//    / SILENCE / UNKNOWN;
//  - synthetic-echo smoke: ERLE drops on pure echo while near-end speech passes.
//
// E3 only: these are synthetic deterministic signals, not E4 physical-device
// numbers (CODING_STANDARDS §6/§8); TEST-BRG-001..010 remain PLANNED/NOT RUN.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "aec_decision.h"
#include "aec_engine_apm.h"
#include "constants.h"
#include "test_framework.h"

using namespace diis::audio;

namespace {

int16_t quantize(double v) {
  if (v > 0.999) v = 0.999;
  if (v < -0.999) v = -0.999;
  return static_cast<int16_t>(v * 32768.0);
}

AecAudioFrame make_frame(const std::vector<int16_t>& samples, std::uint64_t generation,
                         std::uint64_t sequence) {
  AecAudioFrame frame;
  frame.header.generation = generation;
  frame.header.sequence = sequence;
  frame.header.start_sample = sequence * kFrameSamples;
  frame.header.end_sample = (sequence + 1) * kFrameSamples;
  frame.header.monotonic_timestamp_ns = sequence * 10'000'000ULL;
  frame.header.sample_rate = static_cast<std::uint32_t>(kSampleRate);
  frame.header.channels = static_cast<std::uint16_t>(kChannels);
  frame.header.format = AudioFormat::S16LE;
  frame.header.payload_bytes = static_cast<std::uint32_t>(kFramePayloadBytes);
  frame.payload.resize(kFramePayloadBytes);
  std::memcpy(frame.payload.data(), samples.data(), kFramePayloadBytes);
  return frame;
}

AecAudioFrame silence_frame(std::uint64_t generation, std::uint64_t sequence) {
  std::vector<int16_t> samples(kFrameSamples * kChannels, 0);
  return make_frame(samples, generation, sequence);
}

double frame_rms_dbfs(const AecAudioFrame& frame) {
  const std::size_t count = frame.payload.size() / sizeof(int16_t);
  std::vector<int16_t> samples(count);
  std::memcpy(samples.data(), frame.payload.data(), frame.payload.size());
  double sum = 0.0;
  for (int16_t s : samples) {
    const double v = static_cast<double>(s) / 32768.0;
    sum += v * v;
  }
  return 10.0 * std::log10(sum / static_cast<double>(count) + 1e-12);
}

// Deterministic synthetic scene: broadband speech-like render (colored noise
// with 600 ms bursts), acoustic echo path = 3-frame delay * 0.4 gain + 60 dB
// noise floor. Optional near-end speech (300/700 Hz) is added to the capture.
class EchoScene {
 public:
  explicit EchoScene(std::uint64_t generation) : generation_(generation) {
    for (auto& h : history_) h.assign(kFrameSamples, 0.0);
  }

  struct Step {
    AecAudioFrame reference;
    AecAudioFrame capture;
  };

  Step next(bool near_end) {
    const double env = ((frame_index_ % 100) < 60) ? 1.0 : 0.05;
    std::vector<double> current(kFrameSamples, 0.0);
    std::vector<int16_t> ref_samples(kFrameSamples * kChannels, 0);
    for (std::size_t i = 0; i < kFrameSamples; ++i) {
      const double w = next_random();
      lp_ = 0.7 * lp_ + 0.3 * w;
      const double v = 0.55 * env * lp_;
      current[i] = v;
      const int16_t q = quantize(v);
      ref_samples[2 * i] = q;
      ref_samples[2 * i + 1] = q;
    }
    const std::vector<double>& delayed = history_[(frame_index_ + 1) % 4];
    std::vector<int16_t> cap_samples(kFrameSamples * kChannels, 0);
    for (std::size_t i = 0; i < kFrameSamples; ++i) {
      double e = 0.4 * delayed[i] + 0.002 * next_random();
      if (near_end) {
        const double ti = (static_cast<double>(frame_index_) * kFrameSamples + i) / 48000.0;
        e += 0.20 * std::sin(2.0 * M_PI * 300.0 * ti) +
             0.12 * std::sin(2.0 * M_PI * 700.0 * ti);
      }
      const int16_t q = quantize(e);
      cap_samples[2 * i] = q;
      cap_samples[2 * i + 1] = q;
    }
    history_[frame_index_ % 4] = current;
    Step step;
    step.reference = make_frame(ref_samples, generation_, frame_index_);
    step.capture = make_frame(cap_samples, generation_, frame_index_);
    ++frame_index_;
    return step;
  }

 private:
  double next_random() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return static_cast<double>(static_cast<std::int32_t>(rng_)) / 2147483648.0;
  }

  std::uint64_t generation_;
  std::uint64_t frame_index_ = 0;
  std::uint32_t rng_ = 987654321u;
  double lp_ = 0.0;
  std::vector<double> history_[4];
};

ApmAecConfig default_config() { return ApmAecConfig{}; }

}  // namespace

// Contract + geometry + startup config refusal (adapter behavior assertion for
// issue #72; no docs/11 Test ID).
TEST(apm_provider_contract_config_refusal_and_first_frame_adapting) {
  std::string error;
  auto provider = ApmAecProvider::create(default_config(), &error);
  CHECK(provider != nullptr);
  CHECK(error.empty());
  CHECK_EQ(provider->id(), std::string("webrtc-apm"));
  CHECK(provider->available());
  // Before any frame the engine has no evidence.
  CHECK(provider->health() == AecHealth::Unavailable);

  // Invalid thresholds (no hysteresis) refuse startup/configuration.
  ApmAecConfig invalid = default_config();
  invalid.energy_enter_dbfs = -50.0;
  invalid.energy_exit_dbfs = -40.0;
  std::string refusal;
  auto refused = ApmAecProvider::create(invalid, &refusal);
  CHECK(refused == nullptr);
  CHECK(!refusal.empty());

  // First processed frame moves the frozen AEC machine to ADAPTING and keeps
  // the 48 kHz / 2 ch / 480 samples / 1920 B geometry on the cleaned frame.
  const AecAudioFrame silence = silence_frame(1, 0);
  const AecProcessResult result = provider->process(silence);
  CHECK(result.observation.health == AecHealth::Adapting);
  CHECK_EQ(result.cleaned.payload.size(), static_cast<std::size_t>(kFramePayloadBytes));
  CHECK_EQ(result.cleaned.header.sample_rate, static_cast<std::uint32_t>(kSampleRate));
  CHECK_EQ(result.cleaned.header.channels, static_cast<std::uint16_t>(kChannels));
  CHECK_EQ(result.cleaned.header.payload_bytes, static_cast<std::uint32_t>(kFramePayloadBytes));
  CHECK(provider->health() == AecHealth::Adapting);

  // Frames not matching the frozen geometry are rejected, never fed to APM.
  AecAudioFrame bad_reference = silence;
  bad_reference.payload.resize(4);
  provider->pushReference(bad_reference);
  CHECK_EQ(provider->accepted_reference_frames(), 0ULL);
  CHECK_EQ(provider->rejected_frames(), 1ULL);
}

// Health mapping: APM initialization failure -> UNAVAILABLE (never a crash or
// silent downgrade); remaining frames pass through with UNKNOWN near-end.
TEST(apm_provider_init_failure_maps_to_unavailable) {
  ApmAecConfig config = default_config();
  config.fail_apm_init = true;  // fault injection: trigger point = APM create/init
  std::string error;
  auto provider = ApmAecProvider::create(config, &error);
  CHECK(provider != nullptr);
  CHECK(!provider->available());
  CHECK(!provider->last_error().empty());
  CHECK(provider->health() == AecHealth::Unavailable);

  const AecAudioFrame capture = silence_frame(1, 0);
  const AecProcessResult result = provider->process(capture);
  CHECK(result.observation.health == AecHealth::Unavailable);
  CHECK(result.observation.near_end == NearEnd::Unknown);
  CHECK(result.cleaned.payload == capture.payload);

  provider->reset("after-init-failure");
  CHECK(provider->health() == AecHealth::Unavailable);
}

// Health mapping: ADAPTING -> CONVERGED on synthetic echo, DEGRADED on the
// docs/05 10 s convergence timeout, and reset returns to ADAPTING.
TEST(apm_provider_health_mapping_converged_degraded_and_reset) {
  ApmAecConfig config = default_config();
  std::string error;
  auto provider = ApmAecProvider::create(config, &error);
  CHECK(provider != nullptr);

  EchoScene scene(1);
  bool saw_adapting = false;
  for (int f = 0; f < 340; ++f) {
    const auto step = scene.next(false);
    provider->pushReference(step.reference);
    const AecProcessResult result = provider->process(step.capture);
    if (result.observation.health == AecHealth::Adapting) saw_adapting = true;
  }
  CHECK(saw_adapting);
  CHECK(provider->health() == AecHealth::Converged);
  CHECK(provider->last_erle_db() >= config.min_erle_db);

  provider->reset("drift");
  CHECK(provider->health() == AecHealth::Adapting);
  CHECK_EQ(provider->reset_count(), 1ULL);
  CHECK_EQ(provider->last_reset_reason(), std::string("drift"));
  {
    const auto step = scene.next(false);
    provider->pushReference(step.reference);
    const AecProcessResult after_reset = provider->process(step.capture);
    CHECK(after_reset.observation.health == AecHealth::Adapting);
  }

  // Degradation: non-converging stream hits the 10 s timeout -> DEGRADED.
  auto timeout_provider = ApmAecProvider::create(config, &error);
  CHECK(timeout_provider != nullptr);
  const std::uint64_t timeout_frames = config.convergence_timeout_frames;
  CHECK_EQ(timeout_frames, 1000ULL);  // docs/05: 10 s convergence timeout
  for (std::uint64_t f = 0; f + 1 < timeout_frames; ++f) {
    const AecProcessResult before = timeout_provider->process(silence_frame(1, f));
    CHECK(before.observation.health != AecHealth::Degraded);
  }
  const AecProcessResult timed_out =
      timeout_provider->process(silence_frame(1, timeout_frames - 1));
  CHECK(timed_out.observation.health == AecHealth::Degraded);
  CHECK(timeout_provider->health() == AecHealth::Degraded);

  timeout_provider->reset("timeout-recovery");
  CHECK(timeout_provider->health() == AecHealth::Adapting);
  const AecProcessResult recovered =
      timeout_provider->process(silence_frame(1, timeout_frames));
  CHECK(recovered.observation.health == AecHealth::Adapting);
}

// reset(reason) returns to ADAPTING and invalidates old-generation evidence:
// reverse_generation advances past the old generation, pre-reset evidence is
// rejected by the frozen gate with REVERSE_GENERATION_MISMATCH, stale reference
// frames are dropped and a new playback generation is stamped on new evidence.
TEST(apm_provider_reset_invalidates_old_generation_evidence) {
  std::string error;
  auto provider = ApmAecProvider::create(default_config(), &error);
  CHECK(provider != nullptr);

  EchoScene old_scene(7);
  AecObservation old_evidence;
  for (int f = 0; f < 340; ++f) {
    const auto step = old_scene.next(false);
    provider->pushReference(step.reference);
    const AecProcessResult result = provider->process(step.capture);
    old_evidence = result.observation;
  }
  CHECK(old_evidence.health == AecHealth::Converged);
  CHECK_EQ(old_evidence.reverse_generation, 7);

  provider->reset("reverse_generation");
  CHECK(provider->health() == AecHealth::Adapting);
  CHECK_EQ(provider->reverse_generation(), 8);

  BargeInContext ctx;
  ctx.playing = true;
  ctx.reference_generation = 8;
  ctx.min_duration_ms = 150;
  const BargeInDecision stale_decision = decideBargeIn(old_evidence, ctx);
  CHECK(!stale_decision.interrupt);
  CHECK(stale_decision.reason == BargeInReason::ReverseGenerationMismatch);

  // Old-generation reference frames arriving after reset are rejected.
  const auto stale_step = old_scene.next(false);
  const std::uint64_t stale_before = provider->stale_reference_frames();
  provider->pushReference(stale_step.reference);
  CHECK_EQ(provider->stale_reference_frames(), stale_before + 1ULL);
  const AecProcessResult after_reset = provider->process(stale_step.capture);
  CHECK_EQ(after_reset.observation.reverse_generation, 8);
  CHECK(after_reset.observation.health == AecHealth::Adapting);

  // A new playback generation advances the evidence generation and makes the
  // previous generation stale.
  EchoScene new_scene(9);
  const auto new_step = new_scene.next(false);
  provider->pushReference(new_step.reference);
  const AecProcessResult new_result = provider->process(new_step.capture);
  CHECK_EQ(new_result.observation.reverse_generation, 9);
  const auto now_stale = new_scene.next(false);
  AecAudioFrame stale_gen8 = now_stale.reference;
  stale_gen8.header.generation = 8;
  const std::uint64_t stale_before_2 = provider->stale_reference_frames();
  provider->pushReference(stale_gen8);
  CHECK_EQ(provider->stale_reference_frames(), stale_before_2 + 1ULL);
}

// Synthetic-echo smoke: on pure echo the cleaned output drops far below the
// capture input (ERLE down); near-end speech added during playback passes
// through the cleaned output and is observed as NEAR_END.
TEST(apm_provider_synthetic_echo_smoke_erle_and_near_end_passthrough) {
  std::string error;
  auto provider = ApmAecProvider::create(default_config(), &error);
  CHECK(provider != nullptr);

  EchoScene scene(1);
  double echo_in_sum = 0.0;
  double echo_out_sum = 0.0;
  int echo_n = 0;
  for (int f = 0; f < 340; ++f) {
    const auto step = scene.next(false);
    provider->pushReference(step.reference);
    const AecProcessResult result = provider->process(step.capture);
    if (f >= 300) {
      echo_in_sum += frame_rms_dbfs(step.capture);
      echo_out_sum += frame_rms_dbfs(result.cleaned);
      ++echo_n;
    }
  }
  CHECK(provider->health() == AecHealth::Converged);
  const double echo_in_avg = echo_in_sum / echo_n;
  const double echo_out_avg = echo_out_sum / echo_n;
  CHECK(echo_in_avg - echo_out_avg >= 10.0);  // ERLE drop on pure echo

  double near_in_sum = 0.0;
  double near_out_sum = 0.0;
  int near_n = 0;
  bool saw_near_end = false;
  std::int64_t max_duration_ms = 0;
  for (int f = 0; f < 45; ++f) {
    const auto step = scene.next(true);
    provider->pushReference(step.reference);
    const AecProcessResult result = provider->process(step.capture);
    CHECK(result.observation.health == AecHealth::Converged);
    if (result.observation.near_end == NearEnd::NearEnd) {
      saw_near_end = true;
      max_duration_ms = std::max(max_duration_ms, result.observation.near_end_duration_ms);
    }
    near_in_sum += frame_rms_dbfs(step.capture);
    near_out_sum += frame_rms_dbfs(result.cleaned);
    ++near_n;
  }
  CHECK(saw_near_end);
  CHECK(max_duration_ms >= 150);
  const double near_in_avg = near_in_sum / near_n;
  const double near_out_avg = near_out_sum / near_n;
  // Near-end speech survives AEC (small attenuation) and is clearly distinct
  // from the suppressed pure-echo output.
  CHECK(near_out_avg >= near_in_avg - 6.0);
  CHECK(near_out_avg >= echo_out_avg + 15.0);
}

// near_end dual-source fusion must emit all four frozen values:
// NEAR_END (VAD + energy agree on speech), ECHO_ONLY (no near-end, reference
// active), SILENCE (no near-end, reference inactive), UNKNOWN (sources disagree).
TEST(apm_provider_near_end_fusion_covers_four_values) {
  std::string error;
  auto provider = ApmAecProvider::create(default_config(), &error);
  CHECK(provider != nullptr);

  EchoScene scene(1);
  AecProcessResult last;
  for (int f = 0; f < 340; ++f) {
    const auto step = scene.next(false);
    provider->pushReference(step.reference);
    last = provider->process(step.capture);
  }
  CHECK(last.observation.health == AecHealth::Converged);
  CHECK(last.observation.near_end == NearEnd::EchoOnly);
  CHECK_EQ(last.observation.near_end_duration_ms, 0);

  bool saw_near_end = false;
  for (int f = 0; f < 45; ++f) {
    const auto step = scene.next(true);
    provider->pushReference(step.reference);
    last = provider->process(step.capture);
    if (last.observation.near_end == NearEnd::NearEnd &&
        last.observation.near_end_duration_ms > 0) {
      saw_near_end = true;
    }
  }
  CHECK(saw_near_end);
  CHECK(last.observation.near_end == NearEnd::NearEnd);

  // SILENCE: no reference activity, no near-end energy, no VAD speech.
  auto silent_provider = ApmAecProvider::create(default_config(), &error);
  CHECK(silent_provider != nullptr);
  for (int f = 0; f < 5; ++f) {
    const AecAudioFrame frame = silence_frame(1, static_cast<std::uint64_t>(f));
    silent_provider->pushReference(frame);
    last = silent_provider->process(frame);
  }
  CHECK(last.observation.near_end == NearEnd::Silence);
  CHECK_EQ(last.observation.near_end_duration_ms, 0);

  // UNKNOWN: VAD detects near-end speech while the energy source stays
  // inactive (thresholds set above the synthetic near-end level).
  ApmAecConfig unknown_config = default_config();
  unknown_config.energy_enter_dbfs = -5.0;
  unknown_config.energy_exit_dbfs = -15.0;
  auto unknown_provider = ApmAecProvider::create(unknown_config, &error);
  CHECK(unknown_provider != nullptr);
  EchoScene near_scene(1);
  bool saw_unknown = false;
  for (int f = 0; f < 45; ++f) {
    const auto step = near_scene.next(true);
    unknown_provider->pushReference(step.reference);
    last = unknown_provider->process(step.capture);
    if (last.observation.near_end == NearEnd::Unknown &&
        last.observation.near_end_duration_ms == 0) {
      saw_unknown = true;
    }
  }
  CHECK(saw_unknown);
}

int main() { return diis::test::run_all(); }
