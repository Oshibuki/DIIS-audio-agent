#include "aec_engine_pw_probe.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <utility>
#include <vector>

#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "constants.h"

namespace diis::audio {

namespace {

constexpr std::size_t kChannelsExpected = kChannels;
constexpr std::size_t kSamplesPerFrame = kFrameSamples;

bool validate_config(const PwProbeAecConfig& config, std::string* error) {
  auto fail = [&](std::string message) {
    if (error != nullptr) *error = std::move(message);
    return false;
  };
  if (!std::isfinite(config.energy_enter_dbfs) ||
      !std::isfinite(config.energy_exit_dbfs) ||
      !std::isfinite(config.reference_active_dbfs) ||
      !std::isfinite(config.max_residual_echo_dbfs) ||
      !std::isfinite(config.degraded_residual_echo_dbfs)) {
    return fail("PwProbeAecConfig thresholds must be finite numbers");
  }
  if (!(config.energy_enter_dbfs > config.energy_exit_dbfs)) {
    return fail("PwProbeAecConfig energy_enter_dbfs must be greater than energy_exit_dbfs (hysteresis)");
  }
  if (config.energy_enter_dbfs > 0.0 || config.energy_exit_dbfs <= -140.0) {
    return fail("PwProbeAecConfig energy thresholds must be within (-140, 0] dBFS");
  }
  if (config.reference_active_dbfs > 0.0 || config.reference_active_dbfs <= -140.0) {
    return fail("PwProbeAecConfig reference_active_dbfs must be within (-140, 0] dBFS");
  }
  if (config.reference_active_hold_frames == 0) {
    return fail("PwProbeAecConfig reference_active_hold_frames must be >= 1");
  }
  if (config.estimated_min_converged_frames == 0) {
    return fail("PwProbeAecConfig estimated_min_converged_frames must be >= 1");
  }
  if (config.convergence_timeout_frames < config.estimated_min_converged_frames) {
    return fail("PwProbeAecConfig convergence_timeout_frames must be >= estimated_min_converged_frames");
  }
  if (config.min_reference_active_frames == 0) {
    return fail("PwProbeAecConfig min_reference_active_frames must be >= 1");
  }
  if (config.max_residual_echo_dbfs > 0.0 || config.max_residual_echo_dbfs <= -140.0) {
    return fail("PwProbeAecConfig max_residual_echo_dbfs must be within (-140, 0] dBFS");
  }
  if (config.degraded_residual_echo_dbfs > 0.0 ||
      config.degraded_residual_echo_dbfs <= -140.0) {
    return fail("PwProbeAecConfig degraded_residual_echo_dbfs must be within (-140, 0] dBFS");
  }
  if (!(config.degraded_residual_echo_dbfs > config.max_residual_echo_dbfs)) {
    return fail("PwProbeAecConfig degraded_residual_echo_dbfs must be greater than "
                "max_residual_echo_dbfs (hysteresis)");
  }
  if (config.degrade_window_frames == 0) {
    return fail("PwProbeAecConfig degrade_window_frames must be >= 1");
  }
  return true;
}

bool valid_frame(const AecAudioFrame& frame) {
  return frame.header.sample_rate == static_cast<std::uint32_t>(kSampleRate) &&
         frame.header.channels == static_cast<std::uint16_t>(kChannelsExpected) &&
         frame.header.format == AudioFormat::S16LE &&
         frame.header.payload_bytes == static_cast<std::uint32_t>(kFramePayloadBytes) &&
         frame.payload.size() == kFramePayloadBytes;
}

double mean_square(const std::uint8_t* payload) {
  double sum = 0.0;
  std::int16_t sample = 0;
  for (std::size_t i = 0; i < kFramePayloadBytes; i += sizeof(std::int16_t)) {
    std::memcpy(&sample, payload + i, sizeof(sample));
    const double v = static_cast<double>(sample) / 32768.0;
    sum += v * v;
  }
  return sum / static_cast<double>(kSamplesPerFrame * kChannelsExpected);
}

double power_to_dbfs(double power) {
  return 10.0 * std::log10(power + 1e-12);
}

constexpr std::int64_t kFrameDurationMs =
    static_cast<std::int64_t>(kFrameSamples * 1000 / kSampleRate);  // 10 ms

std::string trim(std::string s) {
  auto not_space = [](unsigned char c) { return !std::isspace(c); };
  s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
  s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
  return s;
}

bool run_command(const std::string& exe, const std::vector<std::string>& args,
                 std::string* output, int* exit_code) {
  output->clear();
  if (exit_code != nullptr) *exit_code = -1;
  int pipe_fds[2] = {-1, -1};
  if (pipe(pipe_fds) != 0) {
    *output = "pipe() failed";
    return false;
  }
  std::vector<char*> argv;
  argv.reserve(args.size() + 2);
  argv.push_back(const_cast<char*>(exe.c_str()));
  for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
  argv.push_back(nullptr);

  const pid_t pid = fork();
  if (pid < 0) {
    close(pipe_fds[0]);
    close(pipe_fds[1]);
    *output = "fork() failed";
    return false;
  }
  if (pid == 0) {
    close(pipe_fds[0]);
    dup2(pipe_fds[1], STDOUT_FILENO);
    dup2(pipe_fds[1], STDERR_FILENO);
    close(pipe_fds[1]);
    execvp(exe.c_str(), argv.data());
    _exit(127);
  }
  close(pipe_fds[1]);
  char buffer[512];
  ssize_t n = 0;
  while ((n = read(pipe_fds[0], buffer, sizeof(buffer))) > 0) {
    output->append(buffer, static_cast<std::size_t>(n));
  }
  close(pipe_fds[0]);
  int status = 0;
  if (waitpid(pid, &status, 0) < 0) {
    *output += "waitpid() failed";
    return false;
  }
  *output = trim(*output);
  if (exit_code != nullptr) {
    *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  }
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool is_digits(const std::string& s) {
  if (s.empty()) return false;
  return std::all_of(s.begin(), s.end(),
                     [](unsigned char c) { return std::isdigit(c) != 0; });
}

}  // namespace

PactlEchoCancelControl::PactlEchoCancelControl(std::string pactl_binary)
    : pactl_binary_(std::move(pactl_binary)) {}

bool PactlEchoCancelControl::module_binary_present() const {
  const char* env_path = std::getenv("DIIS_PW_ECHO_CANCEL_MODULE");
  if (env_path != nullptr && env_path[0] != '\0') {
    std::error_code ec;
    return std::filesystem::exists(env_path, ec);
  }
  static const char* kCandidates[] = {
      "/usr/lib/x86_64-linux-gnu/pipewire-0.3/libpipewire-module-echo-cancel.so",
      "/usr/lib/pipewire-0.3/libpipewire-module-echo-cancel.so",
      "/usr/lib64/pipewire-0.3/libpipewire-module-echo-cancel.so",
      "/usr/local/lib/pipewire-0.3/libpipewire-module-echo-cancel.so",
  };
  for (const char* path : kCandidates) {
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) return true;
  }
  return false;
}

PwEchoCancelLoadResult PactlEchoCancelControl::load(
    const PwEchoCancelLoadRequest& request) {
  PwEchoCancelLoadResult result;
  if (!module_binary_present()) {
    result.error =
        "PipeWire module libpipewire-module-echo-cancel.so is not present";
    return result;
  }
  if (request.source_name.empty()) {
    result.error = "source_name must not be empty";
    return result;
  }
  if (request.sink_name.empty()) {
    result.error = "sink_name must not be empty";
    return result;
  }
  std::vector<std::string> args = {
      "load-module",
      "module-echo-cancel",
      "source_name=" + request.source_name,
      "sink_name=" + request.sink_name,
  };
  if (!request.source_master.empty()) {
    args.push_back("source_master=" + request.source_master);
  }
  if (!request.sink_master.empty()) {
    args.push_back("sink_master=" + request.sink_master);
  }
  if (!request.aec_method.empty()) {
    args.push_back("aec_method=" + request.aec_method);
  }
  args.push_back("rate=" + std::to_string(request.rate));
  args.push_back("channels=" + std::to_string(request.channels));

  std::string output;
  int code = -1;
  if (!run_command(pactl_binary_, args, &output, &code)) {
    result.error = "pactl load-module module-echo-cancel failed (exit " +
                   std::to_string(code) + "): " + output;
    return result;
  }
  if (!is_digits(output)) {
    result.error = "pactl returned a non-numeric module id: " + output;
    return result;
  }
  result.ok = true;
  result.module_id = output;
  return result;
}

bool PactlEchoCancelControl::unload(const std::string& module_id,
                                    std::string* error) {
  if (!is_digits(module_id)) {
    if (error != nullptr) *error = "invalid module id: " + module_id;
    return false;
  }
  std::string output;
  int code = -1;
  if (!run_command(pactl_binary_, {"unload-module", module_id}, &output, &code)) {
    if (error != nullptr) {
      *error = "pactl unload-module " + module_id + " failed (exit " +
               std::to_string(code) + "): " + output;
    }
    return false;
  }
  return true;
}

struct PwProbeAecProvider::Impl {
  explicit Impl(PwProbeAecConfig cfg, std::unique_ptr<PwEchoCancelControl> ctl)
      : config(std::move(cfg)), control(std::move(ctl)) {}

  void reset_estimation_state() {
    reference_attached = false;
    frames_since_reference = 0;
    ref_active_frames = 0;
    residual_accum_power = 0.0;
    residual_accum_frames = 0;
    converged_latched = false;
    degraded_latched = false;
    energy_active = false;
    reference_active_frames_left = 0;
    near_end_duration_ms = 0;
    last_clean_rms_dbfs = -120.0;
    estimated_residual_dbfs = -120.0;
    degrade_ring.clear();
    degrade_ring_sum = 0.0;
    degrade_ring_next = 0;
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

  void add_residual_sample(double power) {
    residual_accum_power += power;
    ++residual_accum_frames;
    estimated_residual_dbfs = power_to_dbfs(residual_accum_power /
                                            static_cast<double>(residual_accum_frames));
    if (converged_latched && !degraded_latched) {
      if (degrade_ring.size() < config.degrade_window_frames) {
        degrade_ring.push_back(power);
        degrade_ring_sum += power;
      } else {
        degrade_ring_sum -= degrade_ring[degrade_ring_next];
        degrade_ring[degrade_ring_next] = power;
        degrade_ring_sum += power;
        degrade_ring_next =
            (degrade_ring_next + 1) % config.degrade_window_frames;
      }
      if (degrade_ring.size() == config.degrade_window_frames) {
        const double avg =
            degrade_ring_sum / static_cast<double>(degrade_ring.size());
        if (power_to_dbfs(avg) > config.degraded_residual_echo_dbfs) {
          degraded_latched = true;
          health = AecHealth::Degraded;
        }
      }
    }
  }

  void update_health(bool reference_active) {
    if (!loaded) {
      health = AecHealth::Unavailable;
      return;
    }
    if (degraded_latched) {
      health = AecHealth::Degraded;
      return;
    }
    if (converged_latched) {
      health = AecHealth::Converged;
      return;
    }
    health = AecHealth::Adapting;
    if (!reference_attached) return;
    if (frames_since_reference >= config.estimated_min_converged_frames &&
        residual_accum_frames >= config.min_reference_active_frames) {
      if (estimated_residual_dbfs <= config.max_residual_echo_dbfs) {
        converged_latched = true;
        health = AecHealth::Converged;
        degrade_ring.clear();
        degrade_ring_sum = 0.0;
        degrade_ring_next = 0;
        return;
      }
    }
    if (frames_since_reference >= config.convergence_timeout_frames) {
      degraded_latched = true;
      health = AecHealth::Degraded;
    }
    (void)reference_active;
  }

  const std::string id{"pw-echo-cancel-probe"};
  PwProbeAecConfig config;
  std::unique_ptr<PwEchoCancelControl> control;

  bool loaded = false;
  std::string module_id;
  std::string error;
  std::string last_reset_reason;

  AecHealth health = AecHealth::Unavailable;
  std::uint64_t reverse_generation = 0;
  bool reference_attached = false;

  std::uint64_t frames_since_reference = 0;
  std::uint64_t ref_active_frames = 0;
  double residual_accum_power = 0.0;
  std::uint64_t residual_accum_frames = 0;
  bool converged_latched = false;
  bool degraded_latched = false;
  bool energy_active = false;
  std::uint64_t reference_active_frames_left = 0;
  std::int64_t near_end_duration_ms = 0;

  std::vector<double> degrade_ring;
  double degrade_ring_sum = 0.0;
  std::size_t degrade_ring_next = 0;

  // Diagnostics (monotonic totals).
  std::uint64_t processed_frames = 0;
  std::uint64_t accepted_reference_frames = 0;
  std::uint64_t stale_reference_frames = 0;
  std::uint64_t rejected_frames = 0;
  std::uint64_t reset_count = 0;
  std::uint64_t load_count = 0;
  std::uint64_t unload_count = 0;
  double last_clean_rms_dbfs = -120.0;
  double estimated_residual_dbfs = -120.0;
};

PwProbeAecProvider::PwProbeAecProvider(PwProbeAecConfig config,
                                       std::unique_ptr<PwEchoCancelControl> control)
    : impl_(std::make_unique<Impl>(std::move(config), std::move(control))) {}

PwProbeAecProvider::~PwProbeAecProvider() = default;

std::unique_ptr<PwProbeAecProvider> PwProbeAecProvider::create(
    const PwProbeAecConfig& config,
    std::unique_ptr<PwEchoCancelControl> control, std::string* error) {
  std::string why;
  if (!validate_config(config, &why)) {
    if (error != nullptr) *error = std::move(why);
    return nullptr;
  }
  if (error != nullptr) error->clear();
  return std::make_unique<PwProbeAecProvider>(config, std::move(control));
}

const std::string& PwProbeAecProvider::id() const { return impl_->id; }

PwEchoCancelLoadResult PwProbeAecProvider::load() {
  Impl& s = *impl_;
  ++s.load_count;
  PwEchoCancelLoadResult result;
  if (s.loaded) {
    result.ok = true;
    result.module_id = s.module_id;
    return result;
  }
  if (s.config.fail_load) {
    s.error = "PwProbeAecProvider load failed: fault injection fail_load";
    s.health = AecHealth::Unavailable;
    result.error = s.error;
    return result;
  }
  if (!s.control || !s.control->module_binary_present()) {
    s.error = "PipeWire module libpipewire-module-echo-cancel.so is not present";
    s.health = AecHealth::Unavailable;
    result.error = s.error;
    return result;
  }
  result = s.control->load(s.config.module);
  if (!result.ok) {
    s.error = result.error.empty() ? "module-echo-cancel load failed" : result.error;
    s.health = AecHealth::Unavailable;
    return result;
  }
  s.loaded = true;
  s.module_id = result.module_id;
  s.error.clear();
  s.reset_estimation_state();
  s.health = AecHealth::Adapting;
  return result;
}

bool PwProbeAecProvider::unload(std::string* error) {
  Impl& s = *impl_;
  if (!s.loaded) return true;
  std::string why;
  if (!s.control || !s.control->unload(s.module_id, &why)) {
    s.error = why.empty() ? "module-echo-cancel unload failed" : why;
    if (error != nullptr) *error = s.error;
    return false;
  }
  s.loaded = false;
  s.module_id.clear();
  ++s.unload_count;
  s.reset_estimation_state();
  s.health = AecHealth::Unavailable;
  if (error != nullptr) error->clear();
  return true;
}

bool PwProbeAecProvider::loaded() const { return impl_->loaded; }
const std::string& PwProbeAecProvider::module_id() const { return impl_->module_id; }

void PwProbeAecProvider::pushReference(const AecAudioFrame& frame) {
  Impl& s = *impl_;
  if (!valid_frame(frame)) {
    ++s.rejected_frames;
    return;
  }
  if (!s.loaded) return;
  if (frame.header.generation < s.reverse_generation) {
    ++s.stale_reference_frames;
    return;
  }
  if (frame.header.generation > s.reverse_generation) {
    s.reverse_generation = frame.header.generation;
  }
  if (!s.reference_attached) {
    s.reference_attached = true;
    s.frames_since_reference = 0;
  }
  const double ref_rms = power_to_dbfs(mean_square(frame.payload.data()));
  if (ref_rms >= s.config.reference_active_dbfs) {
    s.reference_active_frames_left = s.config.reference_active_hold_frames;
  }
  ++s.accepted_reference_frames;
}

AecProcessResult PwProbeAecProvider::process(const AecAudioFrame& capture) {
  Impl& s = *impl_;
  AecProcessResult result;
  if (!valid_frame(capture)) {
    ++s.rejected_frames;
    result.cleaned = capture;
    result.observation = s.make_observation(NearEnd::Unknown, 0);
    return result;
  }
  if (!s.loaded) {
    result.cleaned = capture;
    result.observation = s.make_observation(NearEnd::Unknown, 0);
    return result;
  }

  const bool reference_active = s.reference_active_frames_left > 0;
  const double clean_power = mean_square(capture.payload.data());
  const double clean_rms = power_to_dbfs(clean_power);
  s.last_clean_rms_dbfs = clean_rms;

  if (!s.energy_active) {
    if (clean_rms >= s.config.energy_enter_dbfs) s.energy_active = true;
  } else if (clean_rms <= s.config.energy_exit_dbfs) {
    s.energy_active = false;
  }

  ++s.processed_frames;
  if (s.reference_attached) ++s.frames_since_reference;
  // Residual estimate uses every reference-active frame. Route B has no raw
  // capture/VAD, so it cannot separate loud near-end speech from residual echo;
  // counting it as residual is conservative (it delays convergence and can
  // degrade an already-converged stream rather than mistaking echo for speech).
  if (s.reference_attached && reference_active) {
    ++s.ref_active_frames;
    s.add_residual_sample(clean_power);
  }
  s.update_health(reference_active);

  NearEnd near_end = NearEnd::Unknown;
  if (s.health == AecHealth::Converged || s.health == AecHealth::Degraded) {
    if (s.energy_active) {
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

  result.cleaned.header = capture.header;
  result.cleaned.header.payload_bytes = static_cast<std::uint32_t>(kFramePayloadBytes);
  result.cleaned.payload = capture.payload;
  result.observation = s.make_observation(near_end, s.near_end_duration_ms);

  if (s.reference_active_frames_left > 0) --s.reference_active_frames_left;
  return result;
}

void PwProbeAecProvider::reset(const std::string& reason) {
  Impl& s = *impl_;
  ++s.reset_count;
  s.last_reset_reason = reason;
  ++s.reverse_generation;
  s.reset_estimation_state();
  s.health = s.loaded ? AecHealth::Adapting : AecHealth::Unavailable;
}

const PwProbeAecConfig& PwProbeAecProvider::config() const { return impl_->config; }
bool PwProbeAecProvider::available() const { return impl_->loaded; }
AecHealth PwProbeAecProvider::health() const { return impl_->health; }

bool PwProbeAecProvider::health_is_estimated() const {
  return impl_->health != AecHealth::Unavailable;
}

std::string PwProbeAecProvider::health_label() const {
  switch (impl_->health) {
    case AecHealth::Unavailable: return "UNAVAILABLE";
    case AecHealth::Adapting: return "ADAPTING (estimated)";
    case AecHealth::Converged: return "CONVERGED (estimated)";
    case AecHealth::Degraded: return "DEGRADED (estimated)";
  }
  return "UNAVAILABLE";
}

const char* PwProbeAecProvider::health_basis() const {
  return "estimated: module-echo-cancel exposes no convergence/residual state";
}

const char* PwProbeAecProvider::near_end_source() const {
  return "energy_single_source (module exposes no VAD)";
}

std::int64_t PwProbeAecProvider::reverse_generation() const {
  return static_cast<std::int64_t>(impl_->reverse_generation);
}
const std::string& PwProbeAecProvider::last_error() const { return impl_->error; }
const std::string& PwProbeAecProvider::last_reset_reason() const {
  return impl_->last_reset_reason;
}
std::uint64_t PwProbeAecProvider::processed_frames() const {
  return impl_->processed_frames;
}
std::uint64_t PwProbeAecProvider::accepted_reference_frames() const {
  return impl_->accepted_reference_frames;
}
std::uint64_t PwProbeAecProvider::stale_reference_frames() const {
  return impl_->stale_reference_frames;
}
std::uint64_t PwProbeAecProvider::rejected_frames() const {
  return impl_->rejected_frames;
}
std::uint64_t PwProbeAecProvider::reset_count() const { return impl_->reset_count; }
std::uint64_t PwProbeAecProvider::load_count() const { return impl_->load_count; }
std::uint64_t PwProbeAecProvider::unload_count() const {
  return impl_->unload_count;
}
bool PwProbeAecProvider::reference_attached() const {
  return impl_->reference_attached;
}
double PwProbeAecProvider::last_clean_rms_dbfs() const {
  return impl_->last_clean_rms_dbfs;
}
double PwProbeAecProvider::estimated_residual_dbfs() const {
  return impl_->estimated_residual_dbfs;
}

}  // namespace diis::audio
