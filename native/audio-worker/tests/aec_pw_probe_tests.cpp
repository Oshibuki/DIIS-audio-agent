// Issue #73 (P6-V4) CI unit tests — route B PipeWire module-echo-cancel POC
// adapter (frozen AECProvider contract, estimated health annotation, single-
// source energy near-end, generation invalidation and lifecycle seam).
//
// E3 only: deterministic frames and a fake module control. No PipeWire graph,
// no audio device, no E4 numbers; TEST-BRG-001..010 remain PLANNED/NOT RUN.
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "aec_decision.h"
#include "aec_engine_pw_probe.h"
#include "constants.h"
#include "test_framework.h"

using namespace diis::audio;

namespace {

std::vector<int16_t> make_samples(double amplitude, int frames = kFrameSamples) {
  std::vector<int16_t> samples(static_cast<std::size_t>(frames) * kChannels);
  for (int i = 0; i < frames; ++i) {
    const double v = amplitude * std::sin(2.0 * M_PI * 440.0 * i / 48000.0);
    const auto q = static_cast<int16_t>(std::max(-0.99, std::min(0.99, v)) * 32767.0);
    samples[static_cast<std::size_t>(i) * 2] = q;
    samples[static_cast<std::size_t>(i) * 2 + 1] = q;
  }
  return samples;
}

AecAudioFrame make_frame(double amplitude, std::uint64_t generation,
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
  const auto samples = make_samples(amplitude);
  frame.payload.resize(kFramePayloadBytes);
  std::memcpy(frame.payload.data(), samples.data(), kFramePayloadBytes);
  return frame;
}

AecAudioFrame silence_frame(std::uint64_t generation, std::uint64_t sequence) {
  AecAudioFrame frame = make_frame(0.0, generation, sequence);
  std::fill(frame.payload.begin(), frame.payload.end(), 0);
  return frame;
}

class FakeControl final : public PwEchoCancelControl {
 public:
  bool present = true;
  bool fail_load = false;
  bool fail_unload = false;
  int load_calls = 0;
  int unload_calls = 0;
  std::string module_id = "4242";
  PwEchoCancelLoadRequest last_request;

  bool module_binary_present() const override { return present; }

  PwEchoCancelLoadResult load(const PwEchoCancelLoadRequest& request) override {
    ++load_calls;
    last_request = request;
    PwEchoCancelLoadResult result;
    if (!present || fail_load) {
      result.error = "fake load failure";
      return result;
    }
    result.ok = true;
    result.module_id = module_id;
    return result;
  }

  bool unload(const std::string& id, std::string* error) override {
    ++unload_calls;
    if (fail_unload) {
      if (error != nullptr) *error = "fake unload failure";
      return false;
    }
    if (id != module_id) {
      if (error != nullptr) *error = "unexpected module id";
      return false;
    }
    return true;
  }
};

PwProbeAecConfig fast_config() {
  PwProbeAecConfig cfg;
  cfg.estimated_min_converged_frames = 10;
  cfg.convergence_timeout_frames = 50;
  cfg.min_reference_active_frames = 2;
  cfg.degrade_window_frames = 5;
  return cfg;
}

void feed(PwProbeAecProvider& provider, std::uint64_t& seq, double ref_amp,
          double clean_amp, std::uint64_t generation = 1) {
  provider.pushReference(make_frame(ref_amp, generation, seq));
  const auto result = provider.process(make_frame(clean_amp, generation, seq));
  (void)result;
  ++seq;
}

}  // namespace

TEST(load_failure_reports_unavailable_without_estimate_label) {
  auto control = std::make_unique<FakeControl>();
  control->present = false;
  FakeControl* raw = control.get();
  PwProbeAecProvider provider(PwProbeAecConfig{}, std::move(control));
  const auto result = provider.load();
  CHECK(!result.ok);
  CHECK(raw->load_calls == 0);
  CHECK(!provider.loaded());
  CHECK(provider.health() == AecHealth::Unavailable);
  CHECK(!provider.health_is_estimated());
  CHECK(provider.health_label() == "UNAVAILABLE");
  CHECK(!provider.last_error().empty());

  const auto frame = make_frame(0.1, 1, 0);
  const auto processed = provider.process(frame);
  CHECK(processed.cleaned.payload == frame.payload);
  CHECK(processed.observation.health == AecHealth::Unavailable);
  CHECK(processed.observation.near_end == NearEnd::Unknown);
  CHECK(processed.observation.near_end_duration_ms == 0);
}

TEST(load_fault_injection_and_missing_binary) {
  {
    auto control = std::make_unique<FakeControl>();
    control->fail_load = true;
    PwProbeAecProvider provider(PwProbeAecConfig{}, std::move(control));
    const auto result = provider.load();
    CHECK(!result.ok);
    CHECK(result.error.find("fake load failure") != std::string::npos);
    CHECK(provider.health() == AecHealth::Unavailable);
  }
  {
    auto control = std::make_unique<FakeControl>();
    FakeControl* raw = control.get();
    PwProbeAecConfig cfg;
    cfg.fail_load = true;
    PwProbeAecProvider provider(cfg, std::move(control));
    const auto result = provider.load();
    CHECK(!result.ok);
    CHECK(raw->load_calls == 0);
    CHECK(provider.last_error().find("fail_load") != std::string::npos);
  }
}

TEST(frozen_provider_contract_and_load_parameters) {
  auto control = std::make_unique<FakeControl>();
  FakeControl* raw = control.get();
  PwProbeAecConfig cfg = fast_config();
  cfg.module.source_name = "diis-ec-source";
  cfg.module.sink_name = "diis-ec-sink";
  cfg.module.source_master = "diis-loop.monitor";
  cfg.module.sink_master = "diis-loop";
  auto provider_ptr = PwProbeAecProvider::create(cfg, std::move(control), nullptr);
  CHECK(provider_ptr != nullptr);
  PwProbeAecProvider& provider = *provider_ptr;
  CHECK(provider.id() == "pw-echo-cancel-probe");

  const auto loaded = provider.load();
  CHECK(loaded.ok);
  CHECK(loaded.module_id == "4242");
  CHECK(raw->load_calls == 1);
  CHECK(raw->last_request.source_name == "diis-ec-source");
  CHECK(raw->last_request.sink_name == "diis-ec-sink");
  CHECK(raw->last_request.source_master == "diis-loop.monitor");
  CHECK(raw->last_request.sink_master == "diis-loop");
  CHECK(provider.loaded());
  CHECK(provider.module_id() == "4242");
  CHECK(provider.available());
  CHECK(provider.health() == AecHealth::Adapting);
  CHECK(provider.health_is_estimated());
  CHECK(provider.health_label() == "ADAPTING (estimated)");
  CHECK(std::string(provider.health_basis()).find("estimated") != std::string::npos);

  provider.pushReference(make_frame(0.1, 1, 0));
  const auto capture = make_frame(0.25, 1, 0);
  const auto processed = provider.process(capture);
  CHECK(processed.cleaned.header.sample_rate == capture.header.sample_rate);
  CHECK(processed.cleaned.header.sequence == capture.header.sequence);
  CHECK(processed.cleaned.payload == capture.payload);
  CHECK(processed.observation.health == AecHealth::Adapting);
  CHECK(processed.observation.near_end == NearEnd::Unknown);
  CHECK(processed.observation.reverse_generation == 1);
  CHECK(!processed.observation.reference_gap);
  CHECK(provider.health_label().find("(estimated)") != std::string::npos);
}

TEST(estimation_window_reports_near_end_unknown_then_converges) {
  auto control = std::make_unique<FakeControl>();
  PwProbeAecConfig cfg = fast_config();
  cfg.estimated_min_converged_frames = 12;
  cfg.min_reference_active_frames = 3;
  auto provider_ptr = PwProbeAecProvider::create(cfg, std::move(control), nullptr);
  CHECK(provider_ptr != nullptr);
  PwProbeAecProvider& provider = *provider_ptr;
  CHECK(provider.load().ok);

  std::uint64_t seq = 0;
  // Outside-window loud cleaned speech must still report UNKNOWN until the
  // estimated convergence window completes (docs/22 route B).
  for (int i = 0; i < 6; ++i) {
    provider.pushReference(make_frame(0.3, 1, seq));
    const auto out = provider.process(make_frame(0.3, 1, seq));
    CHECK(out.observation.health == AecHealth::Adapting);
    CHECK(out.observation.near_end == NearEnd::Unknown);
    ++seq;
  }
  // Reset the residual estimate with a quiet stream and let it converge.
  provider.reset("test_clean_stream");
  seq = 0;
  for (int i = 0; i < 12; ++i) {
    provider.pushReference(make_frame(0.3, 2, seq));
    const auto out = provider.process(silence_frame(2, seq));
    if (i < 11) {
      CHECK(out.observation.health == AecHealth::Adapting);
    } else {
      CHECK(out.observation.health == AecHealth::Converged);
      CHECK(out.observation.near_end == NearEnd::EchoOnly);
    }
    ++seq;
  }
  CHECK(provider.health() == AecHealth::Converged);
  CHECK(provider.health_is_estimated());
  CHECK(provider.health_label() == "CONVERGED (estimated)");
  CHECK(std::string(provider.near_end_source()).find("energy_single_source") !=
        std::string::npos);
}

TEST(timeout_without_residual_reduction_degrades) {
  auto control = std::make_unique<FakeControl>();
  PwProbeAecConfig cfg = fast_config();
  cfg.estimated_min_converged_frames = 5;
  cfg.convergence_timeout_frames = 20;
  cfg.min_reference_active_frames = 2;
  cfg.max_residual_echo_dbfs = -45.0;
  cfg.degraded_residual_echo_dbfs = -35.0;
  auto provider_ptr = PwProbeAecProvider::create(cfg, std::move(control), nullptr);
  CHECK(provider_ptr != nullptr);
  PwProbeAecProvider& provider = *provider_ptr;
  CHECK(provider.load().ok);

  std::uint64_t seq = 0;
  for (int i = 0; i < 19; ++i) {
    feed(provider, seq, 0.3, 0.01);  // ~-40 dBFS residual > -45 threshold
    CHECK(provider.health() == AecHealth::Adapting);
  }
  feed(provider, seq, 0.3, 0.01);
  CHECK(provider.health() == AecHealth::Degraded);
  CHECK(provider.health_label() == "DEGRADED (estimated)");
  const auto out = provider.process(silence_frame(1, seq));
  CHECK(out.observation.health == AecHealth::Degraded);
}

TEST(converged_stream_degrades_when_residual_rises_and_reset_invalidates) {
  auto control = std::make_unique<FakeControl>();
  PwProbeAecConfig cfg = fast_config();
  cfg.estimated_min_converged_frames = 5;
  cfg.convergence_timeout_frames = 100;
  cfg.min_reference_active_frames = 2;
  cfg.degrade_window_frames = 4;
  cfg.max_residual_echo_dbfs = -45.0;
  cfg.degraded_residual_echo_dbfs = -35.0;
  auto provider_ptr = PwProbeAecProvider::create(cfg, std::move(control), nullptr);
  CHECK(provider_ptr != nullptr);
  PwProbeAecProvider& provider = *provider_ptr;
  CHECK(provider.load().ok);

  std::uint64_t seq = 0;
  for (int i = 0; i < 6; ++i) feed(provider, seq, 0.3, 0.0);
  CHECK(provider.health() == AecHealth::Converged);

  // Reference-active loud residual (0.05 amplitude ~ -26 dBFS) exceeds the
  // degrade hysteresis; conservative route B estimate fails closed.
  for (int i = 0; i < 4; ++i) feed(provider, seq, 0.3, 0.05);
  CHECK(provider.health() == AecHealth::Degraded);
  CHECK(provider.health_label() == "DEGRADED (estimated)");

  // Reset advances reverse_generation and old evidence fails closed.
  const auto before = provider.process(silence_frame(1, seq));
  const std::int64_t old_gen = before.observation.reverse_generation;
  provider.reset("device_change");
  CHECK(provider.health() == AecHealth::Adapting);
  CHECK(provider.reverse_generation() == old_gen + 1);
  CHECK(provider.reset_count() == 1);
  CHECK(provider.last_reset_reason() == "device_change");
  const BargeInContext ctx{true, provider.reverse_generation(), 0};
  AecObservation stale = before.observation;
  stale.health = AecHealth::Converged;
  stale.near_end = NearEnd::NearEnd;
  stale.reverse_generation = old_gen;
  CHECK(decideBargeIn(stale, ctx).reason == BargeInReason::ReverseGenerationMismatch);

  // Stale reference generation is rejected; new generation is accepted.
  const auto stale_refs_before = provider.stale_reference_frames();
  provider.pushReference(make_frame(0.3, 1, seq));
  CHECK(provider.stale_reference_frames() == stale_refs_before + 1);
  provider.pushReference(make_frame(0.3, 3, seq));
  CHECK(provider.stale_reference_frames() == stale_refs_before + 1);
  CHECK(provider.reverse_generation() == 3);
}

TEST(near_end_single_source_hysteresis_and_duration) {
  auto control = std::make_unique<FakeControl>();
  PwProbeAecConfig cfg = fast_config();
  cfg.estimated_min_converged_frames = 5;
  cfg.convergence_timeout_frames = 100;
  cfg.min_reference_active_frames = 2;
  cfg.energy_enter_dbfs = -40.0;
  cfg.energy_exit_dbfs = -50.0;
  auto provider_ptr = PwProbeAecProvider::create(cfg, std::move(control), nullptr);
  CHECK(provider_ptr != nullptr);
  PwProbeAecProvider& provider = *provider_ptr;
  CHECK(provider.load().ok);

  std::uint64_t seq = 0;
  for (int i = 0; i < 6; ++i) {
    provider.pushReference(make_frame(0.3, 1, seq));
    provider.process(silence_frame(1, seq));
    ++seq;
  }
  CHECK(provider.health() == AecHealth::Converged);

  // Reference active + quiet cleaned -> ECHO_ONLY.
  provider.pushReference(make_frame(0.3, 1, seq));
  auto out = provider.process(silence_frame(1, seq));
  CHECK(out.observation.near_end == NearEnd::EchoOnly);
  CHECK(out.observation.near_end_duration_ms == 0);
  ++seq;

  // Wait past reference hold -> silence is SILENCE.
  for (int i = 0; i < 4; ++i) {
    out = provider.process(silence_frame(1, seq));
    ++seq;
  }
  CHECK(out.observation.near_end == NearEnd::Silence);

  // Loud cleaned speech -> NEAR_END and duration accumulates 10 ms/frame.
  for (int i = 0; i < 3; ++i) {
    out = provider.process(make_frame(0.25, 1, seq));
    ++seq;
  }
  CHECK(out.observation.near_end == NearEnd::NearEnd);
  CHECK(out.observation.near_end_duration_ms == 30);

  // Between exit and enter thresholds: hysteresis holds NEAR_END.
  out = provider.process(make_frame(0.005, 1, seq));  // ~-45 dBFS
  ++seq;
  CHECK(out.observation.near_end == NearEnd::NearEnd);
  CHECK(out.observation.near_end_duration_ms == 40);

  // Below exit threshold -> leaves NEAR_END and resets duration.
  out = provider.process(silence_frame(1, seq));
  ++seq;
  CHECK(out.observation.near_end == NearEnd::Silence);
  CHECK(out.observation.near_end_duration_ms == 0);
}

TEST(frame_validation_and_generation_bounds) {
  auto control = std::make_unique<FakeControl>();
  PwProbeAecProvider provider(fast_config(), std::move(control));
  CHECK(provider.load().ok);

  AecAudioFrame bad = make_frame(0.1, 1, 0);
  bad.header.sample_rate = 16000;
  provider.pushReference(bad);
  const auto out = provider.process(bad);
  CHECK(provider.rejected_frames() == 2);
  CHECK(out.cleaned.payload == bad.payload);
  CHECK(out.observation.near_end == NearEnd::Unknown);

  provider.pushReference(make_frame(0.1, 5, 1));
  CHECK(provider.reverse_generation() == 5);
  provider.pushReference(make_frame(0.1, 4, 2));
  CHECK(provider.stale_reference_frames() == 1);
  CHECK(provider.accepted_reference_frames() == 1);
}

TEST(lifecycle_idempotence_and_unload_failure) {
  auto control = std::make_unique<FakeControl>();
  FakeControl* raw = control.get();
  PwProbeAecProvider provider(fast_config(), std::move(control));
  CHECK(provider.load().ok);
  CHECK(provider.load().ok);
  CHECK(raw->load_calls == 1);

  raw->fail_unload = true;
  std::string error;
  CHECK(!provider.unload(&error));
  CHECK(error.find("fake unload failure") != std::string::npos);
  CHECK(provider.loaded());
  CHECK(!provider.last_error().empty());

  raw->fail_unload = false;
  CHECK(provider.unload(&error));
  CHECK(!provider.loaded());
  CHECK(provider.health() == AecHealth::Unavailable);
  CHECK(provider.unload(&error));  // idempotent, no second control call
  CHECK(raw->unload_calls == 2);
  const auto out = provider.process(make_frame(0.1, 1, 0));
  CHECK(out.observation.health == AecHealth::Unavailable);

  CHECK(provider.load().ok);
  CHECK(raw->load_calls == 2);
  CHECK(provider.loaded());
  CHECK(provider.health() == AecHealth::Adapting);
}

TEST(config_refusal_and_estimated_annotation_contract) {
  {
    auto control = std::make_unique<FakeControl>();
    PwProbeAecConfig cfg = fast_config();
    cfg.energy_enter_dbfs = -50.0;
    cfg.energy_exit_dbfs = -40.0;
    std::string error;
    CHECK(PwProbeAecProvider::create(cfg, std::move(control), &error) == nullptr);
    CHECK(!error.empty());
  }
  {
    auto control = std::make_unique<FakeControl>();
    PwProbeAecConfig cfg = fast_config();
    cfg.estimated_min_converged_frames = 0;
    CHECK(PwProbeAecProvider::create(cfg, std::move(control), nullptr) == nullptr);
  }
  {
    auto control = std::make_unique<FakeControl>();
    PwProbeAecConfig cfg = fast_config();
    cfg.convergence_timeout_frames = 5;
    cfg.estimated_min_converged_frames = 10;
    CHECK(PwProbeAecProvider::create(cfg, std::move(control), nullptr) == nullptr);
  }
  {
    auto control = std::make_unique<FakeControl>();
    PwProbeAecConfig cfg = fast_config();
    cfg.degraded_residual_echo_dbfs = cfg.max_residual_echo_dbfs;
    CHECK(PwProbeAecProvider::create(cfg, std::move(control), nullptr) == nullptr);
  }
  {
    auto control = std::make_unique<FakeControl>();
    PwProbeAecConfig cfg = fast_config();
    CHECK(PwProbeAecProvider::create(cfg, std::move(control), nullptr) != nullptr);
  }
}

int main() { return diis::test::run_all(); }
