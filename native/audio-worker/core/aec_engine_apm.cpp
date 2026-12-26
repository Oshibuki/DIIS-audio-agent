#include "aec_engine_apm.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

#include "constants.h"
#include "modules/audio_processing/include/audio_processing.h"

namespace diis::audio {

namespace {

constexpr std::size_t kApmChannels = kChannels;
constexpr std::size_t kApmSamplesPerFrame = kFrameSamples;

bool validate_apm_config(const ApmAecConfig& config, std::string* error) {
  auto fail = [&](std::string message) {
    if (error != nullptr) *error = std::move(message);
    return false;
  };
  if (!std::isfinite(config.energy_enter_dbfs) ||
      !std::isfinite(config.energy_exit_dbfs) ||
      !std::isfinite(config.reference_active_dbfs) ||
      !std::isfinite(config.min_erle_db) ||
      !std::isfinite(config.max_divergent_filter_fraction) ||
      !std::isfinite(config.max_residual_echo_likelihood)) {
    return fail("ApmAecConfig thresholds must be finite numbers");
  }
  if (!(config.energy_enter_dbfs > config.energy_exit_dbfs)) {
    return fail("ApmAecConfig energy_enter_dbfs must be greater than energy_exit_dbfs (hysteresis)");
  }
  if (config.energy_enter_dbfs > 0.0 || config.energy_exit_dbfs <= -140.0) {
    return fail("ApmAecConfig energy thresholds must be within (-140, 0] dBFS");
  }
  if (config.reference_active_dbfs > 0.0 || config.reference_active_dbfs <= -140.0) {
    return fail("ApmAecConfig reference_active_dbfs must be within (-140, 0] dBFS");
  }
  if (config.reference_active_hold_frames == 0) {
    return fail("ApmAecConfig reference_active_hold_frames must be >= 1");
  }
  if (config.min_converged_frames == 0) {
    return fail("ApmAecConfig min_converged_frames must be >= 1");
  }
  if (config.min_erle_db < 0.0) {
    return fail("ApmAecConfig min_erle_db must be >= 0");
  }
  if (config.convergence_timeout_frames < config.min_converged_frames) {
    return fail("ApmAecConfig convergence_timeout_frames must be >= min_converged_frames");
  }
  if (!(config.max_divergent_filter_fraction > 0.0 &&
        config.max_divergent_filter_fraction <= 1.0)) {
    return fail("ApmAecConfig max_divergent_filter_fraction must be in (0, 1]");
  }
  if (!(config.max_residual_echo_likelihood > 0.0 &&
        config.max_residual_echo_likelihood <= 1.0)) {
    return fail("ApmAecConfig max_residual_echo_likelihood must be in (0, 1]");
  }
  return true;
}

bool valid_apm_frame(const AecAudioFrame& frame) {
  return frame.header.sample_rate == static_cast<std::uint32_t>(kSampleRate) &&
         frame.header.channels == static_cast<std::uint16_t>(kApmChannels) &&
         frame.header.format == AudioFormat::S16LE &&
         frame.header.payload_bytes == static_cast<std::uint32_t>(kFramePayloadBytes) &&
         frame.payload.size() == kFramePayloadBytes;
}

double rms_dbfs(const std::int16_t* samples, std::size_t count) {
  if (count == 0) return -120.0;
  double sum = 0.0;
  for (std::size_t i = 0; i < count; ++i) {
    const double v = static_cast<double>(samples[i]) / 32768.0;
    sum += v * v;
  }
  return 10.0 * std::log10(sum / static_cast<double>(count) + 1e-12);
}

constexpr std::int64_t kFrameDurationMs =
    static_cast<std::int64_t>(kFrameSamples * 1000 / kSampleRate);  // 10 ms

}  // namespace

struct ApmAecProvider::Impl {
  explicit Impl(ApmAecConfig cfg) : config(cfg) {
    reverse_in_.assign(kApmSamplesPerFrame * kApmChannels, 0);
    reverse_out_.assign(kApmSamplesPerFrame * kApmChannels, 0);
    capture_in_.assign(kApmSamplesPerFrame * kApmChannels, 0);
    capture_out_.assign(kApmSamplesPerFrame * kApmChannels, 0);

    std::string why;
    if (!validate_apm_config(config, &why)) {
      fatal = true;
      error = std::move(why);
      return;
    }
    if (config.fail_apm_init) {
      fatal = true;
      error = "WebRTC APM initialization failed: fault injection fail_apm_init";
      return;
    }
    apm_.reset(webrtc::AudioProcessingBuilder().Create());
    if (apm_ == nullptr) {
      fatal = true;
      error = "WebRTC AudioProcessingBuilder::Create failed";
      return;
    }
    webrtc::AudioProcessing::Config apm_config;
    apm_config.echo_canceller.enabled = true;
    apm_config.echo_canceller.mobile_mode = false;
    apm_config.echo_canceller.enforce_high_pass_filtering = true;
    apm_config.voice_detection.enabled = true;  // built-in VAD (voice_detected stat)
    apm_config.high_pass_filter.enabled = true;
    apm_config.noise_suppression.enabled = false;
    apm_config.transient_suppression.enabled = false;
    apm_config.gain_controller1.enabled = false;
    apm_config.gain_controller2.enabled = false;
    apm_config.residual_echo_detector.enabled = true;
    apm_config.level_estimation.enabled = true;
    apm_config.pipeline.multi_channel_capture = true;
    apm_config.pipeline.multi_channel_render = true;
    apm_->ApplyConfig(apm_config);
    const int rc = apm_->Initialize();
    if (rc != webrtc::AudioProcessing::kNoError) {
      fatal = true;
      error = "WebRTC AudioProcessing::Initialize failed (code " +
              std::to_string(rc) + ")";
      apm_.reset();
    }
  }

  AecObservation make_observation(NearEnd near_end, std::int64_t duration_ms) const {
    AecObservation obs;
    obs.health = health;
    obs.near_end = near_end;
    obs.reference_gap = false;
    obs.reverse_generation = static_cast<std::int64_t>(reverse_generation);
    obs.near_end_duration_ms = duration_ms;
    return obs;
  }

  void mark_fatal(std::string message) {
    fatal = true;
    health = AecHealth::Unavailable;
    error = std::move(message);
    apm_.reset();
  }

  void update_health(const webrtc::AudioProcessingStats& stats) {
    if (fatal) {
      health = AecHealth::Unavailable;
      return;
    }
    const double divergent = stats.divergent_filter_fraction.value_or(0.0);
    const double residual = stats.residual_echo_likelihood_recent_max.value_or(0.0);
    const bool degraded_now =
        divergent > config.max_divergent_filter_fraction ||
        residual >= config.max_residual_echo_likelihood;
    if (degraded_latched || degraded_now) {
      degraded_latched = true;
      health = AecHealth::Degraded;
      return;
    }
    if (converged_latched) {
      health = AecHealth::Converged;
      return;
    }
    const double erle = stats.echo_return_loss_enhancement.value_or(0.0);
    if (frames_since_reset >= config.min_converged_frames &&
        erle >= config.min_erle_db) {
      converged_latched = true;
      health = AecHealth::Converged;
      return;
    }
    if (frames_since_reset >= config.convergence_timeout_frames) {
      degraded_latched = true;
      health = AecHealth::Degraded;
      return;
    }
    health = AecHealth::Adapting;
  }

  const std::string id{"webrtc-apm"};
  ApmAecConfig config;
  webrtc::StreamConfig stream_config{static_cast<int>(kSampleRate), kApmChannels};
  std::unique_ptr<webrtc::AudioProcessing> apm_;
  std::vector<std::int16_t> reverse_in_;
  std::vector<std::int16_t> reverse_out_;
  std::vector<std::int16_t> capture_in_;
  std::vector<std::int16_t> capture_out_;

  bool fatal = false;
  std::string error;
  bool started = false;
  AecHealth health = AecHealth::Unavailable;

  std::uint64_t reverse_generation = 0;
  std::uint64_t frames_since_reset = 0;
  bool converged_latched = false;
  bool degraded_latched = false;
  bool energy_active = false;
  std::uint64_t reference_active_frames_left = 0;
  std::int64_t near_end_duration_ms = 0;

  // Diagnostics (monotonic totals).
  std::uint64_t processed_frames = 0;
  std::uint64_t accepted_reference_frames = 0;
  std::uint64_t stale_reference_frames = 0;
  std::uint64_t rejected_frames = 0;
  std::uint64_t reset_count = 0;
  std::string last_reset_reason;
  double last_erle_db = 0.0;
  double last_clean_rms_dbfs = -120.0;
};

ApmAecProvider::ApmAecProvider() : impl_(std::make_unique<Impl>(ApmAecConfig{})) {}

ApmAecProvider::ApmAecProvider(ApmAecConfig config)
    : impl_(std::make_unique<Impl>(std::move(config))) {}

ApmAecProvider::~ApmAecProvider() = default;

std::unique_ptr<ApmAecProvider> ApmAecProvider::create(const ApmAecConfig& config,
                                                       std::string* error) {
  std::string why;
  if (!validate_apm_config(config, &why)) {
    if (error != nullptr) *error = std::move(why);
    return nullptr;
  }
  if (error != nullptr) error->clear();
  return std::make_unique<ApmAecProvider>(config);
}

const std::string& ApmAecProvider::id() const { return impl_->id; }

void ApmAecProvider::pushReference(const AecAudioFrame& frame) {
  Impl& s = *impl_;
  if (!valid_apm_frame(frame)) {
    ++s.rejected_frames;
    return;
  }
  if (s.fatal) {
    return;
  }
  if (frame.header.generation < s.reverse_generation) {
    ++s.stale_reference_frames;
    return;
  }
  if (frame.header.generation > s.reverse_generation) {
    s.reverse_generation = frame.header.generation;
  }
  if (!s.started) {
    s.started = true;
    s.health = AecHealth::Adapting;
  }
  std::memcpy(s.reverse_in_.data(), frame.payload.data(), kFramePayloadBytes);
  const double ref_rms =
      rms_dbfs(s.reverse_in_.data(), s.reverse_in_.size());
  if (ref_rms >= s.config.reference_active_dbfs) {
    s.reference_active_frames_left = s.config.reference_active_hold_frames;
  }
  const int rc = s.apm_->ProcessReverseStream(
      s.reverse_in_.data(), s.stream_config, s.stream_config, s.reverse_out_.data());
  if (rc != webrtc::AudioProcessing::kNoError) {
    s.mark_fatal("WebRTC AudioProcessing::ProcessReverseStream failed (code " +
                 std::to_string(rc) + ")");
    return;
  }
  ++s.accepted_reference_frames;
}

AecProcessResult ApmAecProvider::process(const AecAudioFrame& capture) {
  Impl& s = *impl_;
  AecProcessResult result;
  if (!valid_apm_frame(capture)) {
    ++s.rejected_frames;
    result.cleaned = capture;
    result.observation = s.make_observation(NearEnd::Unknown, 0);
    return result;
  }
  if (s.fatal) {
    result.cleaned = capture;
    result.observation = s.make_observation(NearEnd::Unknown, 0);
    return result;
  }
  if (!s.started) {
    s.started = true;
    s.health = AecHealth::Adapting;
  }
  const bool reference_active = s.reference_active_frames_left > 0;
  std::memcpy(s.capture_in_.data(), capture.payload.data(), kFramePayloadBytes);
  const int rc = s.apm_->ProcessStream(
      s.capture_in_.data(), s.stream_config, s.stream_config, s.capture_out_.data());
  if (rc != webrtc::AudioProcessing::kNoError) {
    s.mark_fatal("WebRTC AudioProcessing::ProcessStream failed (code " +
                 std::to_string(rc) + ")");
    result.cleaned = capture;
    result.observation = s.make_observation(NearEnd::Unknown, 0);
    return result;
  }
  ++s.processed_frames;
  ++s.frames_since_reset;

  const webrtc::AudioProcessingStats stats = s.apm_->GetStatistics(true);
  const bool vad = stats.voice_detected.value_or(false);
  s.last_erle_db = stats.echo_return_loss_enhancement.value_or(0.0);
  const double clean_rms =
      rms_dbfs(s.capture_out_.data(), s.capture_out_.size());
  s.last_clean_rms_dbfs = clean_rms;

  // Energy source with dual-threshold hysteresis.
  if (!s.energy_active) {
    if (clean_rms >= s.config.energy_enter_dbfs) s.energy_active = true;
  } else if (clean_rms <= s.config.energy_exit_dbfs) {
    s.energy_active = false;
  }

  // Dual-source fusion (docs/22): agree -> NEAR_END / ECHO_ONLY / SILENCE;
  // disagree -> UNKNOWN (conservative).
  NearEnd near_end = NearEnd::Unknown;
  if (vad == s.energy_active) {
    if (vad) {
      near_end = NearEnd::NearEnd;
    } else {
      near_end = reference_active ? NearEnd::EchoOnly : NearEnd::Silence;
    }
  }
  if (near_end == NearEnd::NearEnd) {
    s.near_end_duration_ms += kFrameDurationMs;
  } else {
    s.near_end_duration_ms = 0;
  }

  s.update_health(stats);

  result.cleaned.header = capture.header;
  result.cleaned.header.payload_bytes = static_cast<std::uint32_t>(kFramePayloadBytes);
  result.cleaned.payload.resize(kFramePayloadBytes);
  std::memcpy(result.cleaned.payload.data(), s.capture_out_.data(), kFramePayloadBytes);
  result.observation = s.make_observation(near_end, s.near_end_duration_ms);

  if (s.reference_active_frames_left > 0) --s.reference_active_frames_left;
  return result;
}

void ApmAecProvider::reset(const std::string& reason) {
  Impl& s = *impl_;
  ++s.reset_count;
  s.last_reset_reason = reason;
  ++s.reverse_generation;
  s.frames_since_reset = 0;
  s.converged_latched = false;
  s.degraded_latched = false;
  s.energy_active = false;
  s.reference_active_frames_left = 0;
  s.near_end_duration_ms = 0;
  s.last_erle_db = 0.0;
  if (s.fatal) {
    s.health = AecHealth::Unavailable;
    return;
  }
  const int rc = s.apm_->Initialize();
  if (rc != webrtc::AudioProcessing::kNoError) {
    s.mark_fatal("WebRTC AudioProcessing::Initialize failed on reset (code " +
                 std::to_string(rc) + ")");
    return;
  }
  s.started = true;
  s.health = AecHealth::Adapting;
}

const ApmAecConfig& ApmAecProvider::config() const { return impl_->config; }
bool ApmAecProvider::available() const { return !impl_->fatal; }
AecHealth ApmAecProvider::health() const { return impl_->health; }
std::int64_t ApmAecProvider::reverse_generation() const {
  return static_cast<std::int64_t>(impl_->reverse_generation);
}
const std::string& ApmAecProvider::last_error() const { return impl_->error; }
const std::string& ApmAecProvider::last_reset_reason() const {
  return impl_->last_reset_reason;
}
std::uint64_t ApmAecProvider::processed_frames() const {
  return impl_->processed_frames;
}
std::uint64_t ApmAecProvider::accepted_reference_frames() const {
  return impl_->accepted_reference_frames;
}
std::uint64_t ApmAecProvider::stale_reference_frames() const {
  return impl_->stale_reference_frames;
}
std::uint64_t ApmAecProvider::rejected_frames() const {
  return impl_->rejected_frames;
}
std::uint64_t ApmAecProvider::reset_count() const { return impl_->reset_count; }
double ApmAecProvider::last_erle_db() const { return impl_->last_erle_db; }
double ApmAecProvider::last_clean_rms_dbfs() const {
  return impl_->last_clean_rms_dbfs;
}

}  // namespace diis::audio
