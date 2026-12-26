// P6-V4 (#73) POC measurement probe — non-Test-ID evaluation tooling.
//
// Replays 10 ms s16le 48 kHz / 2ch PCM frame files through one route A
// (in-process WebRTC APM) or route B (PipeWire module-echo-cancel adapter
// observation replay) provider and emits public-behaviour statistics:
// health/near_end timelines, convergence, gate decisions (pure-echo false
// interruption count), per-frame processing CPU, RSS/PSS delta, and the
// cleaned capture stream for external ERLE analysis.
//
// E3/E4 boundary (CODING_STANDARDS §6/§8): this tool reports real measured
// numbers for the provided input; it never claims TEST-BRG-001..010 PASS.
// Route B health is an estimate and is labelled "(estimated)" in the JSON.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <time.h>
#include <unordered_map>
#include <vector>

#include "aec_decision.h"
#include "aec_engine_apm.h"
#include "aec_engine_pw_probe.h"
#include "constants.h"

using namespace diis::audio;

namespace {

class ReplayLoadedControl final : public PwEchoCancelControl {
 public:
  bool module_binary_present() const override { return true; }
  PwEchoCancelLoadResult load(const PwEchoCancelLoadRequest&) override {
    PwEchoCancelLoadResult result;
    result.ok = true;
    result.module_id = "replay";
    return result;
  }
  bool unload(const std::string&, std::string*) override { return true; }
};

long read_proc_status_kb(const char* key) {
  std::ifstream in("/proc/self/status");
  std::string line;
  const std::string prefix = std::string(key) + ":";
  while (std::getline(in, line)) {
    if (line.rfind(prefix, 0) == 0) {
      std::istringstream iss(line.substr(prefix.size()));
      long value = 0;
      iss >> value;
      return value;
    }
  }
  return -1;
}

long read_proc_pss_kb() {
  std::ifstream in("/proc/self/smaps_rollup");
  std::string line;
  while (std::getline(in, line)) {
    if (line.rfind("Pss:", 0) == 0) {
      std::istringstream iss(line.substr(4));
      long value = 0;
      iss >> value;
      return value;
    }
  }
  return -1;
}

double clock_ns(clockid_t id) {
  timespec ts{};
  clock_gettime(id, &ts);
  return static_cast<double>(ts.tv_sec) * 1e9 + static_cast<double>(ts.tv_nsec);
}

double percentile(std::vector<double> values, double p) {
  if (values.empty()) return 0.0;
  std::sort(values.begin(), values.end());
  const double idx = p * static_cast<double>(values.size() - 1);
  const auto lo = static_cast<std::size_t>(std::floor(idx));
  const auto hi = static_cast<std::size_t>(std::ceil(idx));
  const double frac = idx - static_cast<double>(lo);
  return values[lo] * (1.0 - frac) + values[hi] * frac;
}

bool parse_double(const std::string& s, double* out) {
  try {
    std::size_t pos = 0;
    const double v = std::stod(s, &pos);
    if (pos != s.size()) return false;
    *out = v;
    return true;
  } catch (...) {
    return false;
  }
}

bool parse_u64(const std::string& s, std::uint64_t* out) {
  try {
    std::size_t pos = 0;
    const auto v = std::stoull(s, &pos);
    if (pos != s.size()) return false;
    *out = v;
    return true;
  } catch (...) {
    return false;
  }
}

AecAudioFrame make_frame(const std::uint8_t* payload, std::uint64_t generation,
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
  frame.payload.assign(payload, payload + kFramePayloadBytes);
  return frame;
}

std::string json_escape(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (c == '"' || c == '\\') out.push_back('\\');
    out.push_back(c);
  }
  return out;
}

const char* health_wire(AecHealth h) { return to_string(h); }
const char* near_end_wire(NearEnd n) { return to_string(n); }

struct RunStats {
  std::uint64_t frames = 0;
  std::uint64_t rejected_frames = 0;
  std::uint64_t ref_attached_frame = 0;
  bool have_ref_attached = false;
  std::uint64_t converged_frame = 0;
  bool have_converged = false;
  std::uint64_t health_counts[4] = {0, 0, 0, 0};
  std::uint64_t near_end_counts[4] = {0, 0, 0, 0};
  std::uint64_t reason_counts[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
  std::uint64_t interrupt_count = 0;
  struct Transition {
    std::uint64_t frame = 0;
    std::string value;
    std::string label;
  };
  std::vector<Transition> health_transitions;
  std::vector<Transition> near_end_transitions;
  std::size_t near_end_transitions_truncated = 0;
  std::vector<double> frame_cpu_us;
  std::vector<double> internal_erle;
  std::vector<double> estimated_residual;
  std::uint64_t counter_delta_u64[4] = {0, 0, 0, 0};
  double total_cpu_ms = 0.0;
  double wall_s = 0.0;
};

int health_index(AecHealth h) {
  switch (h) {
    case AecHealth::Unavailable: return 0;
    case AecHealth::Adapting: return 1;
    case AecHealth::Converged: return 2;
    case AecHealth::Degraded: return 3;
  }
  return 0;
}

int near_end_index(NearEnd n) {
  switch (n) {
    case NearEnd::NearEnd: return 0;
    case NearEnd::EchoOnly: return 1;
    case NearEnd::Silence: return 2;
    case NearEnd::Unknown: return 3;
  }
  return 3;
}

int reason_index(BargeInReason r) {
  switch (r) {
    case BargeInReason::Ok: return 0;
    case BargeInReason::NotPlaying: return 1;
    case BargeInReason::AecUnavailable: return 2;
    case BargeInReason::AecNotConverged: return 3;
    case BargeInReason::ReferenceGap: return 4;
    case BargeInReason::NearEndUnknown: return 5;
    case BargeInReason::NoNearEnd: return 6;
    case BargeInReason::ReverseGenerationMismatch: return 7;
    case BargeInReason::TooShort: return 8;
  }
  return 8;
}

}  // namespace

int main(int argc, char** argv) {
  std::unordered_map<std::string, std::string> opts;
  for (int i = 1; i < argc; ++i) {
    std::string key = argv[i];
    if (key.rfind("--", 0) != 0) {
      std::cerr << "unexpected argument: " << key << "\n";
      return 2;
    }
    if (i + 1 >= argc) {
      std::cerr << "missing value for " << key << "\n";
      return 2;
    }
    opts[key] = argv[++i];
  }
  const std::string mode = opts.count("--mode") ? opts["--mode"] : "apm";
  const std::string ref_path = opts.count("--ref") ? opts["--ref"] : "";
  const std::string capture_path = opts.count("--capture") ? opts["--capture"] : "";
  const std::string stats_path = opts.count("--stats") ? opts["--stats"] : "";
  const std::string cleaned_path = opts.count("--cleaned-out") ? opts["--cleaned-out"] : "";
  if (ref_path.empty() || capture_path.empty() || stats_path.empty()) {
    std::cerr << "usage: diis_aec_poc_probe --mode apm|pw-probe --ref ref.pcm "
                 "--capture capture.pcm --stats stats.json [--cleaned-out out.pcm] "
                 "[--min-near-end-ms 150] [--generation 1]\n";
    return 2;
  }
  if (mode != "apm" && mode != "pw-probe") {
    std::cerr << "unknown mode: " << mode << "\n";
    return 2;
  }

  std::uint64_t generation = 1;
  if (opts.count("--generation")) parse_u64(opts["--generation"], &generation);
  std::uint64_t min_near_end_ms = 150;
  if (opts.count("--min-near-end-ms")) parse_u64(opts["--min-near-end-ms"], &min_near_end_ms);

  double energy_enter = -40.0;
  double energy_exit = -50.0;
  double ref_active_dbfs = -45.0;
  if (opts.count("--energy-enter")) parse_double(opts["--energy-enter"], &energy_enter);
  if (opts.count("--energy-exit")) parse_double(opts["--energy-exit"], &energy_exit);
  if (opts.count("--reference-active-dbfs")) parse_double(opts["--reference-active-dbfs"], &ref_active_dbfs);

  std::ifstream ref_in(ref_path, std::ios::binary);
  std::ifstream cap_in(capture_path, std::ios::binary);
  if (!ref_in || !cap_in) {
    std::cerr << "cannot open input files\n";
    return 2;
  }
  std::ofstream cleaned_out;
  if (!cleaned_path.empty()) {
    cleaned_out.open(cleaned_path, std::ios::binary);
    if (!cleaned_out) {
      std::cerr << "cannot open cleaned output\n";
      return 2;
    }
  }

  const long rss_before = read_proc_status_kb("VmRSS");
  const long pss_before = read_proc_pss_kb();
  const double wall_start = clock_ns(CLOCK_MONOTONIC);
  const double cpu_start = clock_ns(CLOCK_PROCESS_CPUTIME_ID);

  std::unique_ptr<ApmAecProvider> apm;
  std::unique_ptr<PwProbeAecProvider> pw;
  std::string provider_id;
  std::string health_basis;
  std::string near_end_source;
  bool estimated_health = false;
  long rss_after_init = rss_before;
  long pss_after_init = pss_before;  // overwritten after provider creation below

  if (mode == "apm") {
    ApmAecConfig cfg;
    cfg.energy_enter_dbfs = energy_enter;
    cfg.energy_exit_dbfs = energy_exit;
    cfg.reference_active_dbfs = ref_active_dbfs;
    if (opts.count("--estimated-min-frames")) {
      std::uint64_t v = cfg.min_converged_frames;
      if (parse_u64(opts["--estimated-min-frames"], &v)) cfg.min_converged_frames = v;
    }
    if (opts.count("--convergence-timeout-frames")) {
      std::uint64_t v = cfg.convergence_timeout_frames;
      if (parse_u64(opts["--convergence-timeout-frames"], &v)) cfg.convergence_timeout_frames = v;
    }
    std::string error;
    apm = ApmAecProvider::create(cfg, &error);
    if (apm == nullptr) {
      std::cerr << "ApmAecProvider::create failed: " << error << "\n";
      return 2;
    }
    provider_id = apm->id();
    health_basis = "engine_internal (WebRTC APM statistics)";
    near_end_source = "dual_source (APM VAD + energy)";
    estimated_health = false;
  } else {
    PwProbeAecConfig cfg;
    cfg.energy_enter_dbfs = energy_enter;
    cfg.energy_exit_dbfs = energy_exit;
    cfg.reference_active_dbfs = ref_active_dbfs;
    if (opts.count("--estimated-min-frames")) {
      std::uint64_t v = cfg.estimated_min_converged_frames;
      if (parse_u64(opts["--estimated-min-frames"], &v)) cfg.estimated_min_converged_frames = v;
    }
    if (opts.count("--convergence-timeout-frames")) {
      std::uint64_t v = cfg.convergence_timeout_frames;
      if (parse_u64(opts["--convergence-timeout-frames"], &v)) cfg.convergence_timeout_frames = v;
    }
    if (opts.count("--min-ref-active-frames")) {
      std::uint64_t v = cfg.min_reference_active_frames;
      if (parse_u64(opts["--min-ref-active-frames"], &v)) cfg.min_reference_active_frames = v;
    }
    if (opts.count("--max-residual-echo-dbfs")) {
      parse_double(opts["--max-residual-echo-dbfs"], &cfg.max_residual_echo_dbfs);
    }
    if (opts.count("--degraded-residual-echo-dbfs")) {
      parse_double(opts["--degraded-residual-echo-dbfs"], &cfg.degraded_residual_echo_dbfs);
    }
    if (opts.count("--degrade-window-frames")) {
      std::uint64_t v = cfg.degrade_window_frames;
      if (parse_u64(opts["--degrade-window-frames"], &v)) cfg.degrade_window_frames = v;
    }
    std::string error;
    pw = PwProbeAecProvider::create(cfg, std::make_unique<ReplayLoadedControl>(), &error);
    if (pw == nullptr) {
      std::cerr << "PwProbeAecProvider::create failed: " << error << "\n";
      return 2;
    }
    const auto loaded = pw->load();
    if (!loaded.ok) {
      std::cerr << "PwProbeAecProvider::load failed: " << loaded.error << "\n";
      return 2;
    }
    provider_id = pw->id();
    health_basis = pw->health_basis();
    near_end_source = pw->near_end_source();
    estimated_health = true;
  }
  rss_after_init = read_proc_status_kb("VmRSS");
  pss_after_init = read_proc_pss_kb();

  RunStats stats;
  std::uint64_t seq = 0;
  std::uint64_t stale_before = 0;
  std::uint64_t reset_before = 0;
  if (mode == "pw-probe") {
    stale_before = pw->stale_reference_frames();
    reset_before = pw->reset_count();
  }
  std::uint64_t ref_accepted_before = 0;
  if (mode == "apm") {
    ref_accepted_before = apm->accepted_reference_frames();
  }

  AecHealth last_health = AecHealth::Unavailable;
  bool have_last_health = false;
  NearEnd last_near_end = NearEnd::Unknown;
  bool have_last_near_end = false;

  std::vector<std::uint8_t> ref_buf(kFramePayloadBytes, 0);
  std::vector<std::uint8_t> cap_buf(kFramePayloadBytes, 0);

  while (true) {
    cap_in.read(reinterpret_cast<char*>(cap_buf.data()),
                static_cast<std::streamsize>(kFramePayloadBytes));
    if (cap_in.gcount() != static_cast<std::streamsize>(kFramePayloadBytes)) break;
    ref_in.read(reinterpret_cast<char*>(ref_buf.data()),
                static_cast<std::streamsize>(kFramePayloadBytes));
    if (ref_in.gcount() != static_cast<std::streamsize>(kFramePayloadBytes)) {
      std::fill(ref_buf.begin(), ref_buf.end(), 0);
    }

    const AecAudioFrame ref_frame = make_frame(ref_buf.data(), generation, seq);
    const AecAudioFrame cap_frame = make_frame(cap_buf.data(), generation, seq);

    const double frame_cpu_start = clock_ns(CLOCK_PROCESS_CPUTIME_ID);
    AecProcessResult result;
    if (mode == "apm") {
      apm->pushReference(ref_frame);
      result = apm->process(cap_frame);
    } else {
      pw->pushReference(ref_frame);
      result = pw->process(cap_frame);
    }
    const double frame_cpu_end = clock_ns(CLOCK_PROCESS_CPUTIME_ID);
    const double frame_cpu_us = (frame_cpu_end - frame_cpu_start) / 1000.0;
    stats.frame_cpu_us.push_back(frame_cpu_us);

    if (cleaned_out.is_open()) {
      cleaned_out.write(reinterpret_cast<const char*>(result.cleaned.payload.data()),
                        static_cast<std::streamsize>(result.cleaned.payload.size()));
    }
    if (!stats.have_ref_attached) {
      const std::uint64_t accepted = (mode == "apm")
                                         ? apm->accepted_reference_frames()
                                         : pw->accepted_reference_frames();
      if (accepted > ref_accepted_before) {
        stats.have_ref_attached = true;
        stats.ref_attached_frame = seq;
      }
    }

    const AecObservation& obs = result.observation;
    stats.health_counts[health_index(obs.health)]++;
    stats.near_end_counts[near_end_index(obs.near_end)]++;
    if (!have_last_health || obs.health != last_health) {
      std::string label;
      if (mode == "pw-probe") {
        // Health label at this frame: reconstruct from enum (the provider has
        // already advanced; current state equals obs state for this frame).
        label = pw->health_label();
      } else {
        label = health_wire(obs.health);
      }
      stats.health_transitions.push_back({seq, health_wire(obs.health), label});
      last_health = obs.health;
      have_last_health = true;
    }
    if (!have_last_near_end || obs.near_end != last_near_end) {
      if (stats.near_end_transitions.size() < 2000) {
        stats.near_end_transitions.push_back({seq, near_end_wire(obs.near_end), ""});
      } else {
        ++stats.near_end_transitions_truncated;
      }
      last_near_end = obs.near_end;
      have_last_near_end = true;
    }
    if (!stats.have_converged && obs.health == AecHealth::Converged) {
      stats.have_converged = true;
      stats.converged_frame = seq;
    }

    const BargeInContext ctx{true, static_cast<std::int64_t>(generation),
                             static_cast<std::int64_t>(min_near_end_ms)};
    const BargeInDecision decision = decideBargeIn(obs, ctx);
    stats.reason_counts[reason_index(decision.reason)]++;
    if (decision.interrupt) ++stats.interrupt_count;

    if (mode == "apm") {
      stats.internal_erle.push_back(apm->last_erle_db());
    } else {
      if (pw->estimated_residual_dbfs() > -119.0) {
        stats.estimated_residual.push_back(pw->estimated_residual_dbfs());
      }
    }
    ++seq;
  }
  stats.frames = seq;

  const double cpu_end = clock_ns(CLOCK_PROCESS_CPUTIME_ID);
  const double wall_end = clock_ns(CLOCK_MONOTONIC);
  stats.total_cpu_ms = (cpu_end - cpu_start) / 1e6;
  stats.wall_s = (wall_end - wall_start) / 1e9;
  const long rss_after = read_proc_status_kb("VmRSS");
  const long pss_after = read_proc_pss_kb();

  // Capture route B final health label before the replay teardown sets it to
  // UNAVAILABLE (the stats describe the processed stream, not teardown).
  std::string pw_health_label_final;
  if (mode == "apm") {
    stats.rejected_frames = apm->rejected_frames();
    stats.counter_delta_u64[0] = apm->stale_reference_frames();
    stats.counter_delta_u64[1] = apm->reset_count();
    stats.counter_delta_u64[2] = apm->accepted_reference_frames();
    stats.counter_delta_u64[3] = apm->processed_frames();
  } else {
    pw_health_label_final = pw->health_label();
    stats.rejected_frames = pw->rejected_frames();
    stats.counter_delta_u64[0] = pw->stale_reference_frames() - stale_before;
    stats.counter_delta_u64[1] = pw->reset_count() - reset_before;
    stats.counter_delta_u64[2] = pw->accepted_reference_frames();
    stats.counter_delta_u64[3] = pw->processed_frames();
    pw->unload();
  }

  const double audio_s = static_cast<double>(stats.frames) * 0.01;
  const long rss_delta = rss_after - rss_before;
  const long pss_delta = pss_after - pss_before;
  const long rss_init_delta = rss_after_init - rss_before;
  const long pss_init_delta = pss_after_init - pss_before;
  const long rss_sampled_max =
      std::max({rss_before, rss_after_init, rss_after});

  std::ofstream out(stats_path);
  if (!out) {
    std::cerr << "cannot write stats\n";
    return 2;
  }
  out << "{\n";
  out << "  \"schema\": \"diis.aec-poc-probe.stats.v1\",\n";
  out << "  \"mode\": \"" << mode << "\",\n";
  out << "  \"provider_id\": \"" << json_escape(provider_id) << "\",\n";
  out << "  \"estimated_health\": " << (estimated_health ? "true" : "false") << ",\n";
  out << "  \"health_basis\": \"" << json_escape(health_basis) << "\",\n";
  out << "  \"near_end_source\": \"" << json_escape(near_end_source) << "\",\n";
  out << "  \"frames\": " << stats.frames << ",\n";
  out << "  \"audio_duration_s\": " << audio_s << ",\n";
  out << "  \"generation\": " << generation << ",\n";
  out << "  \"reference_attached_frame\": "
      << (stats.have_ref_attached ? std::to_string(stats.ref_attached_frame) : "null") << ",\n";
  out << "  \"converged_frame\": "
      << (stats.have_converged ? std::to_string(stats.converged_frame) : "null") << ",\n";
  out << "  \"convergence_ms\": ";
  if (stats.have_converged && stats.have_ref_attached) {
    out << (static_cast<std::int64_t>(stats.converged_frame) -
            static_cast<std::int64_t>(stats.ref_attached_frame)) * 10;
  } else {
    out << "null";
  }
  out << ",\n";
  out << "  \"health_counts\": {\"UNAVAILABLE\": " << stats.health_counts[0]
      << ", \"ADAPTING\": " << stats.health_counts[1]
      << ", \"CONVERGED\": " << stats.health_counts[2]
      << ", \"DEGRADED\": " << stats.health_counts[3] << "},\n";
  out << "  \"near_end_counts\": {\"NEAR_END\": " << stats.near_end_counts[0]
      << ", \"ECHO_ONLY\": " << stats.near_end_counts[1]
      << ", \"SILENCE\": " << stats.near_end_counts[2]
      << ", \"UNKNOWN\": " << stats.near_end_counts[3] << "},\n";
  out << "  \"health_transitions\": [";
  for (std::size_t i = 0; i < stats.health_transitions.size(); ++i) {
    const auto& t = stats.health_transitions[i];
    if (i) out << ",";
    out << "{\"frame\": " << t.frame << ", \"t_ms\": " << t.frame * 10
        << ", \"health\": \"" << t.value << "\", \"health_label\": \""
        << json_escape(t.label) << "\"}";
  }
  out << "],\n";
  out << "  \"near_end_transitions\": [";
  for (std::size_t i = 0; i < stats.near_end_transitions.size(); ++i) {
    const auto& t = stats.near_end_transitions[i];
    if (i) out << ",";
    out << "{\"frame\": " << t.frame << ", \"t_ms\": " << t.frame * 10
        << ", \"near_end\": \"" << t.value << "\"}";
  }
  out << "],\n";
  out << "  \"near_end_transitions_truncated\": "
      << stats.near_end_transitions_truncated << ",\n";
  out << "  \"gate\": {\"playing\": true, \"min_near_end_ms\": " << min_near_end_ms
      << ", \"interrupt_count\": " << stats.interrupt_count << ", \"reason_counts\": {";
  for (int i = 0; i < 9; ++i) {
    if (i) out << ", ";
    static const char* kReasons[] = {"OK", "NOT_PLAYING", "AEC_UNAVAILABLE",
                                     "AEC_NOT_CONVERGED", "REFERENCE_GAP",
                                     "NEAR_END_UNKNOWN", "NO_NEAR_END",
                                     "REVERSE_GENERATION_MISMATCH", "TOO_SHORT"};
    out << "\"" << kReasons[i] << "\": " << stats.reason_counts[i];
  }
  out << "}},\n";
  out << "  \"cpu\": {\"frames\": " << stats.frames
      << ", \"total_cpu_ms\": " << stats.total_cpu_ms
      << ", \"wall_s\": " << stats.wall_s
      << ", \"per_frame_us_mean\": "
      << (stats.frame_cpu_us.empty() ? 0.0
                                     : [&] {
                                         double s = 0.0;
                                         for (double v : stats.frame_cpu_us) s += v;
                                         return s / static_cast<double>(stats.frame_cpu_us.size());
                                       }())
      << ", \"per_frame_us_p50\": " << percentile(stats.frame_cpu_us, 0.50)
      << ", \"per_frame_us_p95\": " << percentile(stats.frame_cpu_us, 0.95)
      << ", \"per_frame_us_p99\": " << percentile(stats.frame_cpu_us, 0.99)
      << ", \"per_frame_us_max\": " << percentile(stats.frame_cpu_us, 1.0)
      << ", \"cpu_percent_of_audio_duration\": "
      << (audio_s > 0.0 ? stats.total_cpu_ms / (audio_s * 1000.0) * 100.0 : 0.0)
      << "},\n";
  out << "  \"memory\": {\"rss_before_kb\": " << rss_before
      << ", \"rss_after_init_kb\": " << rss_after_init
      << ", \"rss_after_kb\": " << rss_after
      << ", \"pss_before_kb\": " << pss_before
      << ", \"pss_after_init_kb\": " << pss_after_init
      << ", \"pss_after_kb\": " << pss_after
      << ", \"rss_delta_kb\": " << rss_delta
      << ", \"pss_delta_kb\": " << pss_delta
      << ", \"rss_init_delta_kb\": " << rss_init_delta
      << ", \"pss_init_delta_kb\": " << pss_init_delta
      << ", \"rss_sampled_max_kb\": " << rss_sampled_max
      << ", \"budget_mb\": 70},\n";
  out << "  \"counters\": {\"rejected_frames\": " << stats.rejected_frames
      << ", \"stale_reference_frames\": " << stats.counter_delta_u64[0]
      << ", \"reset_count\": " << stats.counter_delta_u64[1]
      << ", \"accepted_reference_frames\": " << stats.counter_delta_u64[2]
      << ", \"processed_frames\": " << stats.counter_delta_u64[3] << "}";
  if (mode == "apm") {
    out << ",\n  \"apm_internal\": {\"last_erle_db_p50\": " << percentile(stats.internal_erle, 0.50)
        << ", \"last_erle_db_p10\": " << percentile(stats.internal_erle, 0.10)
        << ", \"last_erle_db_max\": " << percentile(stats.internal_erle, 1.0)
        << ", \"health_label_current\": \"" << health_wire(apm->health()) << "\"}";
  } else {
    out << ",\n  \"pw_probe\": {\"estimated_residual_dbfs_p50\": "
        << percentile(stats.estimated_residual, 0.50)
        << ", \"estimated_residual_dbfs_p10\": " << percentile(stats.estimated_residual, 0.10)
        << ", \"health_label_final\": \"" << json_escape(pw_health_label_final) << "\""
        << ", \"load_count\": " << pw->load_count()
        << ", \"unload_count\": " << pw->unload_count() << "}";
  }
  out << "\n}\n";
  out.close();
  if (!cleaned_out.is_open() && !cleaned_path.empty()) return 2;
  return 0;
}
