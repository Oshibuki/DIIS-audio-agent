// diis-barge-in-harness (issue #77, P6-V8): end-to-end P6 barge-in harness.
//
// Real composition on the target device (PipeWire sink + capture) with the
// PipeWire-free core pieces:
//   BackpressureSubmitter -> frozen P3 PlaybackController/staging FrameRing ->
//   PlaybackSinkCore -> PipeWirePlaybackSink (physical Sink node.name),
//   PlaybackDrainGate (fast-drain cutoff after explicit stop),
//   AecReferenceTap (build-time optional, enabled with --aec apm),
//   AECProvider (off = honest UNAVAILABLE; apm = route A built with
//   DIIS_BUILD_AEC=ON), BargeInEngine (energy near-end + docs/05 state machine
//   + decideBargeIn), PlaybackControl + 0600 UDS control plane speaking the
//   same framed JSON protocol as diis-playback-control-server / the Web console.
//
// Playback source: either a deterministic 4 kHz instrument tone (007/008 and
// the 003 fixture window) or raw s16le 48 kHz mono PCM from a file/stdin
// (decoded and duplicated to stereo, looped at EOF; DEC-P6-010 TTS playback
// material for 001/002/009/010). Modes:
//   prime       submit exactly --prime-frames frames, start the sink, report
//               READY once the external loopback observes playback, then wait
//               for an explicit stop (TEST-BRG-007/008 staging waterlines).
//   continuous  keep the staging ring fed until stop (001/002/009/010 and the
//               003 acoustic interruption fixture windows).
//
// READY / silence instrument: `tone` (Hann Goertzel at --tone-hz, frozen
// DEC-P6-005 007/008 probe) or `rms` (10 ms broadband RMS relative to a
// pre-playback baseline p50 collected before the sink starts; DEC-P6-010 for
// TTS speech material where 4 kHz tone probing does not apply).
//
// External loopback: an independent PipeWireDeviceBackend capture stream
// bound to the runtime-queried HDA capture source. Per 10 ms frame the harness
// records broadband RMS, the Hann-windowed Goertzel level at the playback tone
// and optional probe frequencies (JSONL), optional WAV for manual review, and
// watches for the physical silence point (LoopbackSilenceMonitor, same steady
// clock) after stop acceptance. READY requires the tone to be observed at the
// physical microphone boundary first, so a stop can never be scored against a
// silent room; if the tone never appears the run fails honestly.
//
// Outputs: --stats JSON (stop receipt, timestamps, silence point, cutoff and
// ledger identity counters, gate snapshot), --ledger JSONL (per-frame write
// clock plus a cutoff summary row), --loopback-jsonl, --loopback-wav,
// --observation-jsonl. No audio enters the repository; callers choose paths.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include "aec_near_end.h"
#include "aec_provider.h"
#include "aec_reference_tap.h"
#include "barge_in_engine.h"
#include "barge_in_pcm.h"
#include "constants.h"
#include "frame_ring.h"
#include "handshake.h"
#include "json_lite.h"
#include "loopback_silence_monitor.h"
#include "pipewire_device_backend.h"
#include "pipewire_playback_sink.h"
#include "playback_control.h"
#include "playback_controller.h"
#include "playback_drain_gate.h"
#include "playback_driver.h"
#include "uds.h"

#ifdef DIIS_BARGE_IN_HAVE_APM
#include "aec_engine_apm.h"
#endif

namespace {

using Clock = std::chrono::steady_clock;
using diis::audio::AecAudioFrame;
using diis::audio::AecHealth;
using diis::audio::AecObservation;
using diis::audio::AecProcessResult;
using diis::audio::AECProvider;
using diis::audio::AecReferenceTap;
using diis::audio::AecReferenceTapConfig;
using diis::audio::BackpressureSubmitter;
using diis::audio::BargeInEngine;
using diis::audio::BargeInEngineConfig;
using diis::audio::FrameHeader;
using diis::audio::FrameRing;
using diis::audio::LoopbackSilenceConfig;
using diis::audio::LoopbackSilenceMonitor;
using diis::audio::NearEnd;
using diis::audio::PipeWireBackendConfig;
using diis::audio::PipeWireDeviceBackend;
using diis::audio::PipeWirePlaybackSink;
using diis::audio::PipeWirePlaybackSinkConfig;
using diis::audio::PlaybackControl;
using diis::audio::PlaybackControlEvent;
using diis::audio::PlaybackControlEventKind;
using diis::audio::PlaybackControlSnapshot;
using diis::audio::PlaybackController;
using diis::audio::PlaybackDrainGate;
using diis::audio::PlaybackDrainGateConfig;
using diis::audio::PlaybackPhysicalSilence;
using diis::audio::PlaybackSinkCore;
using diis::audio::PlaybackStopReceipt;
using diis::audio::SubmitResult;

constexpr double kPi = 3.14159265358979323846;
constexpr std::size_t kMaxFrameBytes = 1u << 20;

std::atomic<bool> g_abort{false};
void on_signal(int) { g_abort.store(true); }

std::uint64_t steady_ns() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          Clock::now().time_since_epoch())
          .count());
}

double mono_ms(std::uint64_t ns) { return static_cast<double>(ns) / 1'000'000.0; }

std::string json_escape(const std::string& value) {
  std::string out;
  out.reserve(value.size() + 2);
  for (char c : value) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default: out += c; break;
    }
  }
  return out;
}

std::string num(double v, int precision = 3) {
  if (!std::isfinite(v)) return "null";
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.*f", precision, v);
  return buf;
}

bool parse_u64(const std::string& text, std::uint64_t& out) {
  if (text.empty() || text.size() > 20) return false;
  for (char c : text) {
    if (c < '0' || c > '9') return false;
  }
  out = std::strtoull(text.c_str(), nullptr, 10);
  return true;
}

std::int16_t clamp16(double v) {
  long x = std::lround(v * 32767.0);
  if (x > 32767) x = 32767;
  if (x < -32768) x = -32768;
  return static_cast<std::int16_t>(x);
}

struct Options {
  std::string sink_node;
  std::string capture_source;
  std::string control_socket;
  std::string tx_id = "tx-brg-1";
  std::string session_id = "s1";
  std::uint64_t epoch = 0;
  std::string mode = "prime";  // prime | continuous
  std::uint64_t prime_frames = 100;
  std::string aec = "off";  // off | apm
  std::size_t pw_max_buffer_bytes = 4096;  // one 1024-sample quantum at 48k/2ch/s16
  std::string pcm_path;  // empty = tone source; "-" reads raw s16le mono from stdin
  std::string ready_metric = "auto";  // auto | tone | rms
  std::string silence_metric = "auto";  // auto | tone | rms
  double rms_ready_delta_db = 3.0;
  std::uint32_t rms_ready_frames = 3;
  std::uint32_t rms_baseline_frames = 10;
  double rms_silence_delta_db = 2.0;
  // Frozen calibration tuning (DEC-P6-002/010): also exposed as CLI flags so
  // evidence freezes the exact values handed to the adapter/engine.
  double energy_enter_dbfs = -40.0;
  double energy_exit_dbfs = -50.0;
  std::uint64_t gap_max_missing_frames = 20;
  double tone_hz = 4000.0;
  double tone_level = 0.9;
  std::vector<double> probe_hz;
  double silence_threshold_dbfs = -54.0;  // DEC-P6-005 rev 2 frozen probe threshold
  std::uint32_t silence_hold_ms = 50;
  double tone_present_dbfs = -52.0;  // DEC-P6-005 rev 2 frozen tone-present threshold
  std::uint32_t tone_present_frames = 3;
  double tone_wait_timeout_ms = 3000.0;
  double silence_timeout_ms = 2000.0;
  double post_silence_ms = 100.0;
  double max_seconds = 60.0;
  std::int64_t min_near_end_ms = 150;
  bool no_cutoff = false;
  // Simulation-only deterministic start gate: wait for this file to exist
  // before starting the playback sink (the driver creates it after the
  // own-stream relinker has settled). Empty = no gate (formal E4 unchanged).
  std::string start_gate_file;
  std::string ledger;
  std::string loopback_jsonl;
  std::string loopback_wav;
  std::string observation_jsonl;
  std::string stats;
};

bool parse_args(int argc, char** argv, Options& o) {
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto next = [&](std::string& dst) {
      if (i + 1 >= argc) return false;
      dst = argv[++i];
      return true;
    };
    auto next_num = [&](double& dst) {
      std::string v;
      if (!next(v)) return false;
      char* end = nullptr;
      const double d = std::strtod(v.c_str(), &end);
      if (end == v.c_str() || *end != '\0' || !std::isfinite(d)) return false;
      dst = d;
      return true;
    };
    auto next_u64 = [&](std::uint64_t& dst) {
      std::string v;
      if (!next(v) || !parse_u64(v, dst)) return false;
      return true;
    };
    if (arg == "--sink") {
      if (!next(o.sink_node)) return false;
    } else if (arg == "--capture-source") {
      if (!next(o.capture_source)) return false;
    } else if (arg == "--control-socket") {
      if (!next(o.control_socket)) return false;
    } else if (arg == "--tx-id") {
      if (!next(o.tx_id)) return false;
    } else if (arg == "--session-id") {
      if (!next(o.session_id)) return false;
    } else if (arg == "--epoch") {
      if (!next_u64(o.epoch)) return false;
    } else if (arg == "--mode") {
      if (!next(o.mode) || (o.mode != "prime" && o.mode != "continuous")) return false;
    } else if (arg == "--prime-frames") {
      if (!next_u64(o.prime_frames)) return false;
    } else if (arg == "--aec") {
      if (!next(o.aec) || (o.aec != "off" && o.aec != "apm")) return false;
    } else if (arg == "--pcm") {
      if (!next(o.pcm_path) || o.pcm_path.empty()) return false;
    } else if (arg == "--ready-metric") {
      if (!next(o.ready_metric) ||
          (o.ready_metric != "auto" && o.ready_metric != "tone" && o.ready_metric != "rms")) {
        return false;
      }
    } else if (arg == "--silence-metric") {
      if (!next(o.silence_metric) ||
          (o.silence_metric != "auto" && o.silence_metric != "tone" &&
           o.silence_metric != "rms")) {
        return false;
      }
    } else if (arg == "--rms-ready-delta-db") {
      if (!next_num(o.rms_ready_delta_db) || o.rms_ready_delta_db <= 0.0) return false;
    } else if (arg == "--rms-ready-frames") {
      std::uint64_t v = 0;
      if (!next_u64(v) || v == 0 || v > 1000) return false;
      o.rms_ready_frames = static_cast<std::uint32_t>(v);
    } else if (arg == "--rms-baseline-frames") {
      std::uint64_t v = 0;
      if (!next_u64(v) || v == 0 || v > 1000) return false;
      o.rms_baseline_frames = static_cast<std::uint32_t>(v);
    } else if (arg == "--rms-silence-delta-db") {
      if (!next_num(o.rms_silence_delta_db) || o.rms_silence_delta_db <= 0.0) return false;
    } else if (arg == "--energy-enter") {
      if (!next_num(o.energy_enter_dbfs)) return false;
    } else if (arg == "--energy-exit") {
      if (!next_num(o.energy_exit_dbfs)) return false;
    } else if (arg == "--gap-max-missing-frames") {
      if (!next_u64(o.gap_max_missing_frames) || o.gap_max_missing_frames > 10000) return false;
    } else if (arg == "--pw-max-buffer-bytes") {
      std::uint64_t v = 0;
      if (!next_u64(v) || v > (1u << 20)) return false;
      o.pw_max_buffer_bytes = static_cast<std::size_t>(v);
    } else if (arg == "--tone-hz") {
      if (!next_num(o.tone_hz) || !(o.tone_hz > 0.0)) return false;
    } else if (arg == "--tone-level") {
      if (!next_num(o.tone_level) || o.tone_level <= 0.0 || o.tone_level > 1.0) return false;
    } else if (arg == "--probe-hz") {
      std::string v;
      if (!next(v)) return false;
      std::stringstream ss(v);
      std::string part;
      while (std::getline(ss, part, ',')) {
        char* end = nullptr;
        const double d = std::strtod(part.c_str(), &end);
        if (part.empty() || end == part.c_str() || *end != '\0' || !(d > 0.0)) return false;
        o.probe_hz.push_back(d);
      }
    } else if (arg == "--silence-threshold-dbfs") {
      if (!next_num(o.silence_threshold_dbfs)) return false;
    } else if (arg == "--silence-hold-ms") {
      std::uint64_t v = 0;
      if (!next_u64(v) || v == 0 || v > 1000) return false;
      o.silence_hold_ms = static_cast<std::uint32_t>(v);
    } else if (arg == "--tone-present-dbfs") {
      if (!next_num(o.tone_present_dbfs)) return false;
    } else if (arg == "--tone-present-frames") {
      std::uint64_t v = 0;
      if (!next_u64(v) || v == 0 || v > 1000) return false;
      o.tone_present_frames = static_cast<std::uint32_t>(v);
    } else if (arg == "--tone-wait-timeout-ms") {
      if (!next_num(o.tone_wait_timeout_ms) || o.tone_wait_timeout_ms <= 0) return false;
    } else if (arg == "--silence-timeout-ms") {
      if (!next_num(o.silence_timeout_ms) || o.silence_timeout_ms <= 0) return false;
    } else if (arg == "--post-silence-ms") {
      if (!next_num(o.post_silence_ms) || o.post_silence_ms < 0) return false;
    } else if (arg == "--max-seconds") {
      if (!next_num(o.max_seconds) || o.max_seconds <= 0) return false;
    } else if (arg == "--min-near-end-ms") {
      std::uint64_t v = 0;
      if (!next_u64(v)) return false;
      o.min_near_end_ms = static_cast<std::int64_t>(v);
    } else if (arg == "--no-cutoff") {
      o.no_cutoff = true;
    } else if (arg == "--start-gate-file") {
      if (!next(o.start_gate_file) || o.start_gate_file.empty()) return false;
    } else if (arg == "--ledger") {
      if (!next(o.ledger)) return false;
    } else if (arg == "--loopback-jsonl") {
      if (!next(o.loopback_jsonl)) return false;
    } else if (arg == "--loopback-wav") {
      if (!next(o.loopback_wav)) return false;
    } else if (arg == "--observation-jsonl") {
      if (!next(o.observation_jsonl)) return false;
    } else if (arg == "--stats") {
      if (!next(o.stats)) return false;
    } else {
      std::fprintf(stderr, "unknown or incomplete arg: %s\n", arg.c_str());
      return false;
    }
  }
  if (o.sink_node.empty() || o.control_socket.empty() || o.stats.empty()) return false;
  if (o.mode == "prime" && (o.prime_frames == 0 || o.prime_frames > 200)) return false;
  if (o.aec == "apm" && o.capture_source.empty()) return false;
  if (!std::isfinite(o.energy_enter_dbfs) || !std::isfinite(o.energy_exit_dbfs) ||
      !(o.energy_enter_dbfs > o.energy_exit_dbfs) ||
      o.energy_enter_dbfs > 0.0 || o.energy_exit_dbfs <= -140.0) {
    return false;
  }
  const bool pcm_source = !o.pcm_path.empty();
  if (o.ready_metric == "auto") o.ready_metric = pcm_source ? "rms" : "tone";
  if (o.silence_metric == "auto") o.silence_metric = pcm_source ? "rms" : "tone";
  if ((o.ready_metric == "rms" || o.silence_metric == "rms") &&
      o.capture_source.empty()) {
    return false;
  }
  return true;
}

void usage() {
  std::fprintf(stderr,
               "usage: diis-barge-in-harness --sink <node.name> --control-socket <path>\n"
               "       --stats <path> [--capture-source <node.name>] [--mode prime|continuous]\n"
               "       [--prime-frames N] [--aec off|apm] [--pcm <raw s16le 48k mono|-]\n"
               "       [--ready-metric auto|tone|rms] [--silence-metric auto|tone|rms]\n"
               "       [--rms-ready-delta-db F] [--rms-ready-frames N] [--rms-baseline-frames N]\n"
               "       [--rms-silence-delta-db F] [--energy-enter F] [--energy-exit F]\n"
               "       [--gap-max-missing-frames N] [--tone-hz F] [--tone-level F]\n"
               "       [--probe-hz F[,F...]] [--silence-threshold-dbfs F] [--silence-hold-ms N]\n"
               "       [--tone-present-dbfs F] [--tone-present-frames N] [--no-cutoff]\n"
               "       [--start-gate-file <path>]\n"
               "       [--ledger <path>] [--loopback-jsonl <path>] [--loopback-wav <path>]\n"
               "       [--observation-jsonl <path>] [--max-seconds S] [--tx-id ID]\n");
}

// AEC not loaded: honest UNAVAILABLE observation (TEST-BRG-003).
class DisabledAecProvider final : public AECProvider {
 public:
  const std::string& id() const override { return id_; }
  void pushReference(const AecAudioFrame&) override {}
  AecProcessResult process(const AecAudioFrame& capture) override {
    AecProcessResult r;
    r.cleaned = capture;
    r.observation.health = AecHealth::Unavailable;
    r.observation.near_end = NearEnd::Unknown;
    r.observation.reference_gap = false;
    r.observation.reverse_generation = 0;
    r.observation.near_end_duration_ms = 0;
    return r;
  }
  void reset(const std::string&) override {}

 private:
  std::string id_{"aec-disabled"};
};

// Own nonblocking UDS control server (0600, SO_PEERCRED uid check) so the
// harness event loop stays single-threaded: stop acceptance, gate update and
// physical-silence recording all happen on the same thread as capture/AEC.
struct ControlServer {
  struct Client {
    int fd = -1;
    std::string buf;
    bool hello_done = false;
  };

  ~ControlServer() { close_all(); }

  bool listen(const std::string& path, std::string& error) {
    close_all();
    const auto slash = path.find_last_of('/');
    if (slash != std::string::npos && slash > 0) {
      const std::string dir = path.substr(0, slash);
      if (::mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) {
        error = std::string("mkdir failed: ") + std::strerror(errno);
        return false;
      }
    }
    ::unlink(path.c_str());
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
      error = std::string("socket failed: ") + std::strerror(errno);
      return false;
    }
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (path.size() >= sizeof(addr.sun_path)) {
      error = "socket path too long";
      ::close(fd);
      return false;
    }
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
      error = std::string("bind failed: ") + std::strerror(errno);
      ::close(fd);
      return false;
    }
    ::chmod(path.c_str(), 0600);
    if (::listen(fd, 8) != 0) {
      error = std::string("listen failed: ") + std::strerror(errno);
      ::close(fd);
      return false;
    }
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0) ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    listen_fd_ = fd;
    path_ = path;
    return true;
  }

  void accept_ready_clients() {
    for (;;) {
      const int fd = ::accept4(listen_fd_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
      if (fd < 0) break;
      ucred cred{};
      socklen_t len = sizeof(cred);
      if (::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) != 0 ||
          cred.uid != ::getuid()) {
        ::close(fd);
        continue;
      }
      clients_.push_back(Client{fd, {}, false});
    }
  }

  // Read whatever is available; call handler(fd, body) for every complete
  // frame. Returns false when the client should be dropped.
  template <typename Handler>
  bool service_client(Client& c, Handler&& handler) {
    char tmp[8192];
    for (;;) {
      const ssize_t n = ::recv(c.fd, tmp, sizeof(tmp), 0);
      if (n > 0) {
        c.buf.append(tmp, static_cast<std::size_t>(n));
        if (c.buf.size() > 4 + kMaxFrameBytes) return false;
        continue;
      }
      if (n == 0) return false;
      if (errno == EAGAIN || errno == EWOULDBLOCK) break;
      if (errno == EINTR) continue;
      return false;
    }
    for (;;) {
      if (c.buf.size() < 4) break;
      const auto* b = reinterpret_cast<const unsigned char*>(c.buf.data());
      const std::uint32_t len = (static_cast<std::uint32_t>(b[0]) << 24) |
                                (static_cast<std::uint32_t>(b[1]) << 16) |
                                (static_cast<std::uint32_t>(b[2]) << 8) |
                                static_cast<std::uint32_t>(b[3]);
      if (len == 0 || len > kMaxFrameBytes) return false;
      if (c.buf.size() < 4 + len) break;
      const std::string body = c.buf.substr(4, len);
      c.buf.erase(0, 4 + len);
      if (!handler(c, body)) return false;
    }
    return true;
  }

  bool send(int fd, const std::string& json) { return diis::ipc::send_frame(fd, json); }

  void broadcast(const std::string& json) {
    for (auto& c : clients_) diis::ipc::send_frame(c.fd, json);
  }

  void drop_dead() {
    std::vector<Client> keep;
    keep.reserve(clients_.size());
    for (auto& c : clients_) {
      if (c.fd >= 0) keep.push_back(std::move(c));
    }
    clients_.swap(keep);
  }

  void erase_client(std::size_t index) {
    if (index < clients_.size()) {
      if (clients_[index].fd >= 0) ::close(clients_[index].fd);
      clients_.erase(clients_.begin() + static_cast<std::ptrdiff_t>(index));
    }
  }

  void close_all() {
    for (auto& c : clients_) {
      if (c.fd >= 0) ::close(c.fd);
    }
    clients_.clear();
    if (listen_fd_ >= 0) {
      ::close(listen_fd_);
      listen_fd_ = -1;
    }
    if (!path_.empty()) {
      ::unlink(path_.c_str());
      path_.clear();
    }
  }

  int listen_fd_ = -1;
  std::string path_;
  std::vector<Client> clients_;
};

// Minimal s16le stereo 48 kHz WAV writer (header patched on close).
class WavWriter {
 public:
  bool open(const std::string& path) {
    out_.open(path, std::ios::binary | std::ios::trunc);
    if (!out_) return false;
    const std::array<char, 44> header{};
    out_.write(header.data(), static_cast<std::streamsize>(header.size()));
    return true;
  }
  void write(const std::uint8_t* data, std::size_t bytes) {
    if (!out_) return;
    out_.write(reinterpret_cast<const char*>(data),
               static_cast<std::streamsize>(bytes));
    data_bytes_ += static_cast<std::uint64_t>(bytes);
  }
  void close() {
    if (!out_) return;
    const std::uint32_t rate = 48000;
    const std::uint16_t channels = 2;
    const std::uint16_t bits = 16;
    const std::uint32_t byte_rate = rate * channels * bits / 8;
    const std::uint16_t block_align = channels * bits / 8;
    const std::uint32_t riff = static_cast<std::uint32_t>(36 + data_bytes_);
    const std::uint32_t data = static_cast<std::uint32_t>(data_bytes_);
    auto put32 = [&](std::uint32_t v) {
      const char b[4] = {static_cast<char>(v & 0xff),
                         static_cast<char>((v >> 8) & 0xff),
                         static_cast<char>((v >> 16) & 0xff),
                         static_cast<char>((v >> 24) & 0xff)};
      out_.write(b, 4);
    };
    auto put16 = [&](std::uint16_t v) {
      const char b[2] = {static_cast<char>(v & 0xff), static_cast<char>((v >> 8) & 0xff)};
      out_.write(b, 2);
    };
    out_.seekp(0);
    out_.write("RIFF", 4);
    put32(riff);
    out_.write("WAVEfmt ", 8);
    put32(16);
    put16(1);
    put16(channels);
    put32(rate);
    put32(byte_rate);
    put16(block_align);
    put16(bits);
    out_.write("data", 4);
    put32(data);
    out_.close();
  }
  std::uint64_t data_bytes() const { return data_bytes_; }
  bool is_open() const { return out_.is_open(); }

 private:
  std::ofstream out_;
  std::uint64_t data_bytes_ = 0;
};

std::string receipt_json(const PlaybackStopReceipt& r) {
  return "{\"playback_tx_id\":\"" + json_escape(r.playback_tx_id) +
         "\",\"accepted_ns\":\"" + std::to_string(r.accepted_ns) +
         "\",\"submitted_frontier\":" + std::to_string(r.submitted_frontier) + "}";
}

std::string physical_silence_json(const PlaybackPhysicalSilence& p) {
  return "{\"playback_tx_id\":\"" + json_escape(p.playback_tx_id) +
         "\",\"method\":\"" + json_escape(p.method) +
         "\",\"observed_ns\":\"" + std::to_string(p.observed_ns) +
         "\",\"drain_complete_ns\":\"" + std::to_string(p.drain_complete_ns) +
         "\",\"discarded_unwritten\":" + std::to_string(p.discarded_unwritten) +
         ",\"drain_zero_frames\":" + std::to_string(p.drain_zero_frames) +
         ",\"submitted_frames\":" + std::to_string(p.submitted_frames) +
         ",\"written_frames\":" + std::to_string(p.written_frames) +
         ",\"discarded_stale_frames\":" + std::to_string(p.discarded_stale_frames) +
         ",\"ledger_identity_ok\":" + (p.ledger_identity_ok ? "true" : "false") + "}";
}

std::string status_json(const PlaybackControlSnapshot& s) {
  std::string out = "{\"has_session\":";
  out += s.has_session ? "true" : "false";
  out += ",\"playing\":";
  out += s.playing ? "true" : "false";
  out += ",\"playback_tx_id\":\"" + json_escape(s.playback_tx_id) + "\"";
  out += ",\"session_id\":\"" + json_escape(s.session_id) + "\"";
  out += ",\"epoch\":" + std::to_string(s.epoch);
  out += ",\"aec_health\":\"" + json_escape(s.aec_health) + "\"";
  out += ",\"near_end\":\"" + json_escape(s.near_end) + "\"";
  out += ",\"reference_gap\":";
  out += s.reference_gap ? "true" : "false";
  out += ",\"reverse_generation\":" + std::to_string(s.reverse_generation);
  out += ",\"gate_reason\":\"" + json_escape(s.gate_reason) + "\"";
  out += ",\"last_interrupt\":";
  out += s.last_interrupt ? "true" : "false";
  out += ",\"barge_in_state\":\"" + json_escape(s.barge_in_state) + "\"";
  out += ",\"reason_counts\":{";
  const auto& reason_names = diis::audio::barge_in_reason_names();
  for (std::size_t i = 0; i < reason_names.size(); ++i) {
    if (i > 0) out += ",";
    out += "\"" + json_escape(reason_names[i]) + "\":" +
           std::to_string(s.reason_counts[i]);
  }
  out += "}";
  out += ",\"last_stop_source\":";
  if (s.last_stop_source.has_value()) {
    out += "\"" + json_escape(*s.last_stop_source) + "\"";
  } else {
    out += "null";
  }
  out += ",\"stop_receipt\":";
  if (s.stop_receipt.has_value()) out += receipt_json(*s.stop_receipt);
  else out += "null";
  out += ",\"physical_silence\":";
  if (s.physical_silence.has_value()) out += physical_silence_json(*s.physical_silence);
  else out += "null";
  out += "}";
  return out;
}

std::string event_envelope_json(const PlaybackControlEvent& ev, std::uint64_t seq,
                                const PlaybackControlSnapshot& snap) {
  std::string type;
  std::string payload;
  std::string ts;
  if (ev.kind == PlaybackControlEventKind::StopAccepted) {
    type = "playback.stop_accepted";
    payload = "{\"playback_tx_id\":\"" + json_escape(ev.playback_tx_id) +
              "\",\"submitted_frontier\":" + std::to_string(ev.submitted_frontier) + "}";
    ts = std::to_string(ev.accepted_ns);
  } else {
    type = "playback.physical_silence";
    payload = "{\"playback_tx_id\":\"" + json_escape(ev.playback_tx_id) +
              "\",\"method\":\"" + json_escape(ev.method) + "\"}";
    ts = std::to_string(ev.observed_ns);
  }
  return "{\"protocol_version\":\"0.3\",\"event_id\":\"evt-" + std::to_string(seq) +
         "\",\"correlation_id\":\"" + json_escape(ev.playback_tx_id) +
         "\",\"session_id\":\"" + json_escape(snap.session_id) +
         "\",\"epoch\":" + std::to_string(snap.epoch) +
         ",\"monotonic_timestamp_ns\":\"" + ts + "\",\"type\":\"" + type +
         "\",\"payload\":" + payload + "}";
}

std::string request_id_field(const diis::ipc::JsonObject& object) {
  const auto it = object.find("request_id");
  if (it == object.end() || it->second.type != diis::ipc::JsonValue::Type::Number) return "";
  const double n = it->second.number;
  if (n < 0 || n > 9e15 || n != std::floor(n)) return "";
  return ",\"request_id\":" + std::to_string(static_cast<long long>(n));
}

std::string error_json(const std::string& rid, const std::string& code,
                       const std::string& message) {
  return "{\"type\":\"playback.error\"" + rid + ",\"code\":\"" + json_escape(code) +
         "\",\"message\":\"" + json_escape(message) + "\"}";
}

}  // namespace

int main(int argc, char** argv) {
  Options opts;
  if (!parse_args(argc, argv, opts)) {
    usage();
    return 2;
  }
  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);

  const auto t_start = Clock::now();
  const std::uint64_t t_start_ns = steady_ns();

  // Playback material source: raw s16le 48 kHz mono PCM (file or stdin) when
  // --pcm is set, otherwise the deterministic instrument tone generator.
  diis::audio::harness::PcmFrameSource pcm_source;
  if (!opts.pcm_path.empty()) {
    std::string pcm_err;
    bool pcm_ok = false;
    if (opts.pcm_path == "-") {
      std::vector<std::int16_t> samples;
      pcm_ok = diis::audio::harness::read_pcm_stdin(samples, &pcm_err) &&
               pcm_source.open_samples(std::move(samples), &pcm_err);
    } else {
      pcm_ok = pcm_source.open_path(opts.pcm_path, &pcm_err);
    }
    if (!pcm_ok) {
      std::fprintf(stderr, "PCM source error: %s\n", pcm_err.c_str());
      return 2;
    }
  }

  // ---- frozen P3/P5/P6 core composition ----
  std::vector<std::uint8_t> region(
      FrameRing::required_bytes(diis::audio::kPlaybackRingFrames));
  FrameRing::init_region(region.data(), diis::audio::kPlaybackRingFrames);
  FrameRing staging(region.data(), diis::audio::kPlaybackRingFrames);
  PlaybackController controller(staging);
  std::atomic<std::uint64_t> playback_generation{1};
  BackpressureSubmitter submitter(controller, staging, playback_generation);
  PlaybackSinkCore core(staging, playback_generation);
  AecReferenceTapConfig tap_cfg;
  tap_cfg.enabled = (opts.aec == "apm");
  AecReferenceTap tap(playback_generation, tap_cfg);
  if (tap_cfg.enabled) tap.attach(core);
  PlaybackDrainGateConfig gate_cfg;
  gate_cfg.enabled = !opts.no_cutoff;
  PlaybackDrainGate gate(controller, core, gate_cfg);
  PlaybackControl control(opts.tx_id, opts.session_id, opts.epoch);

  // ---- AEC provider ----
  std::unique_ptr<AECProvider> provider;
  if (opts.aec == "apm") {
#ifdef DIIS_BARGE_IN_HAVE_APM
    diis::audio::ApmAecConfig apm_cfg;
    apm_cfg.energy_enter_dbfs = opts.energy_enter_dbfs;
    apm_cfg.energy_exit_dbfs = opts.energy_exit_dbfs;
    std::string apm_err;
    auto apm = diis::audio::ApmAecProvider::create(apm_cfg, &apm_err);
    if (!apm) {
      std::fprintf(stderr, "AEC APM create failed: %s\n", apm_err.c_str());
      return 2;
    }
    provider = std::move(apm);
#else
    std::fprintf(stderr,
                 "--aec apm requested but this build was configured without "
                 "DIIS_BUILD_AEC=ON\n");
    return 2;
#endif
  } else {
    provider = std::make_unique<DisabledAecProvider>();
  }

  BargeInEngineConfig engine_cfg;
  engine_cfg.min_duration_ms = opts.min_near_end_ms;
  engine_cfg.near_end.energy_enter_dbfs = opts.energy_enter_dbfs;
  engine_cfg.near_end.energy_exit_dbfs = opts.energy_exit_dbfs;
  engine_cfg.gap.max_missing_frames = opts.gap_max_missing_frames;
  BargeInEngine engine(*provider, tap, engine_cfg);
  // Before sink.start() the capture stream only collects the pre-playback
  // broadband-RMS baseline; no reference write-out is expected yet (docs/22
  // rule 1 "startup zero window"). Mark playback idle so the first capture
  // discontinuity / missing-reference frames cannot raise a false reference
  // gap that would immediately trigger reset(reverse_generation+1) and leave
  // the single-generation continuous playback without a valid reference.
  engine.setPlaybackIdle(true);
  control.set_aec_observation("UNAVAILABLE", "UNKNOWN", false, 0);

  // ---- playback sink ----
  PipeWirePlaybackSinkConfig sink_cfg;
  sink_cfg.target_node_name = opts.sink_node;
  sink_cfg.sample_rate = 48000;
  sink_cfg.channels = 2;
  sink_cfg.max_buffer_bytes = opts.pw_max_buffer_bytes;
  PipeWirePlaybackSink sink(sink_cfg, core);
  if (!sink.open()) {
    std::fprintf(stderr, "pipewire playback sink open failed (node=%s)\n",
                 opts.sink_node.c_str());
    return 3;
  }

  // ---- external loopback / capture stream ----
  std::unique_ptr<PipeWireDeviceBackend> capture;
  if (!opts.capture_source.empty()) {
    PipeWireBackendConfig ccfg;
    ccfg.target_node_name = opts.capture_source;
    ccfg.sample_rate = 48000;
    ccfg.channels = 2;
    ccfg.max_buffered_frames = 512;
    capture = std::make_unique<PipeWireDeviceBackend>(ccfg);
    if (!capture->open()) {
      std::fprintf(stderr, "pipewire capture open failed (node=%s)\n",
                   opts.capture_source.c_str());
      sink.stop();
      sink.close();
      return 3;
    }
  }
  const bool loopback_enabled = capture != nullptr;

  // ---- control server ----
  ControlServer server;
  std::string sock_err;
  if (!server.listen(opts.control_socket, sock_err)) {
    std::fprintf(stderr, "control socket listen failed: %s\n", sock_err.c_str());
    if (capture) capture->close();
    sink.stop();
    sink.close();
    return 1;
  }
  std::printf("LISTENING %s tx=%s\n", opts.control_socket.c_str(), opts.tx_id.c_str());
  std::fflush(stdout);

  std::ofstream ledger_out;
  if (!opts.ledger.empty()) ledger_out.open(opts.ledger, std::ios::trunc);
  std::ofstream loopback_out;
  if (!opts.loopback_jsonl.empty()) loopback_out.open(opts.loopback_jsonl, std::ios::trunc);
  std::ofstream obs_out;
  if (!opts.observation_jsonl.empty()) obs_out.open(opts.observation_jsonl, std::ios::trunc);
  WavWriter wav;
  if (!opts.loopback_wav.empty()) wav.open(opts.loopback_wav);

  // ---- session state ----
  bool sink_started = false;
  bool ready = false;
  bool stop_accepted = false;
  bool physical_silence_recorded = false;
  bool tone_timeout_failed = false;
  bool silence_timeout_failed = false;
  std::uint64_t playback_started_ns = 0;
  std::uint64_t ready_ns = 0;
  std::uint64_t accepted_ns = 0;
  std::uint64_t staged_at_stop = 0;
  std::string stop_source;
  std::uint64_t silence_exit_deadline_ns = 0;
  std::uint64_t event_seq = 0;
  std::uint32_t tone_present_run = 0;
  double ready_tone_dbfs = -120.0;
  double pre_stop_tone_max_dbfs = -120.0;
  double post_stop_first_tone_dbfs = -120.0;
  double post_stop_peak_tone_dbfs = -120.0;
  bool post_stop_first_tone_seen = false;
  std::deque<double> recent_tone;
  // Broadband-RMS instrument state (DEC-P6-010 TTS rounds).
  std::vector<double> rms_baseline_values;
  double rms_baseline_dbfs = -120.0;
  bool rms_baseline_ready = false;
  std::uint32_t rms_present_run = 0;
  double ready_rms_dbfs = -120.0;
  double pre_stop_rms_max_dbfs = -120.0;
  double post_stop_first_rms_dbfs = -120.0;
  double post_stop_peak_rms_dbfs = -120.0;
  bool post_stop_first_rms_seen = false;
  std::deque<double> recent_rms;

  std::atomic<bool> producer_stop{false};
  std::atomic<bool> producer_done{false};
  std::atomic<bool> producer_error{false};
  std::atomic<std::uint64_t> producer_frames{0};

  auto emit_line = [](const std::string& line) {
    std::printf("%s\n", line.c_str());
    std::fflush(stdout);
  };

  auto flush_ledger = [&]() {
    if (!ledger_out) return;
    const auto rows = core.drain_ledger();
    for (const auto& e : rows) {
      ledger_out << "{\"gen\":" << e.generation << ",\"seq\":" << e.sequence
                 << ",\"start\":" << e.start_sample << ",\"end\":" << e.end_sample
                 << ",\"ts_ns\":" << e.timestamp_ns << ",\"wts_ns\":" << e.written_ns
                 << ",\"bytes\":" << e.bytes << "}\n";
    }
    ledger_out.flush();
  };

  std::unique_ptr<LoopbackSilenceMonitor> silence_monitor;
  auto configure_silence_monitor = [&](double baseline_dbfs) {
    LoopbackSilenceConfig cfg;
    cfg.threshold_dbfs = opts.silence_metric == "rms"
                             ? baseline_dbfs + opts.rms_silence_delta_db
                             : opts.silence_threshold_dbfs;
    cfg.hold_frames = std::max<std::uint32_t>(1, (opts.silence_hold_ms + 9) / 10);
    silence_monitor = std::make_unique<LoopbackSilenceMonitor>(cfg);
  };
  const bool need_rms_baseline = loopback_enabled &&
      (opts.ready_metric == "rms" || opts.silence_metric == "rms");
  if (!need_rms_baseline) configure_silence_monitor(-120.0);

  // Execute an accepted stop once: quiesce producer, frozen controller stop,
  // receipt capture at the transition instant, cutoff arm, engine state.
  auto execute_stop = [&](const std::string& source, bool explicit_path) -> PlaybackStopReceipt {
    if (stop_accepted) {
      const auto snap = control.snapshot();
      if (snap.stop_receipt.has_value()) return *snap.stop_receipt;
      return PlaybackStopReceipt{};
    }
    producer_stop.store(true);
    submitter.signal_stop();
    for (int i = 0; i < 200 && !producer_done.load(); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    staged_at_stop = submitter.staged_frames();
    pre_stop_tone_max_dbfs = -120.0;
    for (double d : recent_tone) pre_stop_tone_max_dbfs = std::max(pre_stop_tone_max_dbfs, d);
    pre_stop_rms_max_dbfs = -120.0;
    for (double d : recent_rms) pre_stop_rms_max_dbfs = std::max(pre_stop_rms_max_dbfs, d);

    const std::uint64_t now = steady_ns();
    const PlaybackStopReceipt receipt =
        control.accept_stop(controller, core, now, source);
    if (!opts.no_cutoff) {
      gate.trigger(receipt.accepted_ns);
      sink.trigger_cutoff();
    }
    stop_accepted = true;
    accepted_ns = receipt.accepted_ns;
    stop_source = source;
    if (explicit_path) engine.onExplicitStopAccepted(receipt.accepted_ns);
    engine.setPlaybackIdle(true);
    if (silence_monitor) silence_monitor->arm(receipt.accepted_ns);
    emit_line("{\"event\":\"stop_accepted\",\"t_ns\":" + std::to_string(accepted_ns) +
              ",\"source\":\"" + json_escape(source) + "\",\"staged_at_stop\":" +
              std::to_string(staged_at_stop) + "}");
    return receipt;
  };

  engine.setStopAction([&](std::uint64_t) {
    // Auto stop from the gate (AEC converged + near-end evidence); never fires
    // in TEST-BRG-003 (AEC UNAVAILABLE). Engine already moved to STOPPING.
    (void)execute_stop("automatic_barge_in", false);
  });

  // ---- producer thread: tone or PCM frames ----
  std::thread producer([&] {
    std::array<std::uint8_t, diis::audio::kFramePayloadBytes> frame{};
    const double step = 2.0 * kPi * opts.tone_hz / 48000.0;
    double phase = 0.0;
    std::uint64_t produced = 0;
    auto fill_tone = [&]() {
      for (std::size_t i = 0; i < diis::audio::kFrameSamples; ++i) {
        const std::int16_t s = clamp16(opts.tone_level * std::sin(phase));
        phase += step;
        if (phase > 2.0 * kPi) phase -= 2.0 * kPi;
        const std::size_t off = i * 4;
        frame[off] = static_cast<std::uint8_t>(static_cast<std::uint16_t>(s) & 0xff);
        frame[off + 1] = static_cast<std::uint8_t>((static_cast<std::uint16_t>(s) >> 8) & 0xff);
        frame[off + 2] = frame[off];
        frame[off + 3] = frame[off + 1];
      }
    };
    while (!g_abort.load() && !producer_stop.load()) {
      if (opts.mode == "prime" && produced >= opts.prime_frames) break;
      if (!opts.pcm_path.empty()) {
        std::string pcm_err;
        if (!pcm_source.next_frame(frame.data(), frame.size(), &pcm_err)) {
          std::fprintf(stderr, "PCM frame error: %s\n", pcm_err.c_str());
          producer_error.store(true);
          break;
        }
      } else {
        fill_tone();
      }
      bool submitted = false;
      while (!g_abort.load() && !producer_stop.load()) {
        const auto r = submitter.submit_frame(
            frame.data(), frame.size(), std::chrono::milliseconds(10));
        if (r == SubmitResult::Submitted) {
          submitted = true;
          break;
        }
        if (r == SubmitResult::TimedOut) continue;
        break;  // Stopped/Invalid: terminal
      }
      if (!submitted) break;
      ++produced;
      producer_frames.store(produced, std::memory_order_relaxed);
    }
    producer_done.store(true);
  });

  // Observation state for the loop.
  std::string exit_reason = "drain";

  // Handle one control message. Nonblocking socket; responses sent inline.
  auto handle_message = [&](ControlServer::Client& client, const std::string& raw) -> bool {
    diis::ipc::JsonObject object;
    std::string parse_error;
    if (!diis::ipc::parse_object(raw, object, parse_error)) {
      server.send(client.fd, error_json("", "INVALID_ARGUMENT",
                                        "malformed JSON object: " + parse_error));
      return true;
    }
    if (!client.hello_done) {
      const auto ack = diis::ipc::negotiate_hello(raw);
      server.send(client.fd, diis::ipc::hello_ack_to_json(ack));
      if (!ack.accepted) return false;
      client.hello_done = true;
      return true;
    }
    const auto type_it = object.find("type");
    if (type_it == object.end() || type_it->second.type != diis::ipc::JsonValue::Type::String) {
      server.send(client.fd, error_json("", "INVALID_ARGUMENT", "type required"));
      return true;
    }
    const std::string& type = type_it->second.text;
    const std::string rid = request_id_field(object);

    auto send_events = [&](const std::vector<PlaybackControlEvent>& events) {
      const auto snap = control.snapshot();
      for (const auto& ev : events) {
        ++event_seq;
        server.send(client.fd, event_envelope_json(ev, event_seq, snap));
      }
    };

    if (type == "playback.status") {
      server.send(client.fd,
                  "{\"type\":\"playback.status\"" + rid + ",\"status\":" +
                      status_json(control.snapshot()) + "}");
    } else if (type == "playback.explicit_stop") {
      std::string reason = "non_voice_confirmation";
      const auto reason_it = object.find("reason");
      if (reason_it != object.end() &&
          reason_it->second.type == diis::ipc::JsonValue::Type::String &&
          !reason_it->second.text.empty()) {
        reason = reason_it->second.text;
      }
      const auto receipt = execute_stop(reason, true);
      const auto events = control.drain_events();
      server.send(client.fd,
                  "{\"type\":\"playback.stop_receipt\"" + rid + ",\"receipt\":" +
                      receipt_json(receipt) + ",\"source\":\"" + json_escape(reason) + "\"}");
      send_events(events);
    } else if (type == "playback.record_physical_silence") {
      server.send(client.fd,
                  error_json(rid, "UNSUPPORTED",
                             "the harness records physical silence from its external "
                             "loopback channel"));
    } else {
      server.send(client.fd, error_json(rid, "UNSUPPORTED",
                                        "unknown control message type: " + type));
    }
    return true;
  };

  // ---- main event loop (single-threaded: control + capture + timers) ----
  std::uint64_t last_ledger_flush_ns = 0;
  std::uint64_t last_loopback_flush_ns = 0;
  std::uint64_t tone_deadline_ns =
      static_cast<std::uint64_t>(opts.tone_wait_timeout_ms * 1'000'000.0);

  while (!g_abort.load()) {
    const std::uint64_t now = steady_ns();
    const double elapsed = std::chrono::duration<double>(Clock::now() - t_start).count();
    if (elapsed >= opts.max_seconds) {
      exit_reason = stop_accepted ? "max_time" : "no_stop_timeout";
      break;
    }

    // Start the sink once the producer has primed it and (for the broadband
    // RMS instrument) the pre-playback ambient baseline has been collected.
    if (!sink_started) {
      const std::uint64_t need =
          opts.mode == "prime" ? std::min<std::uint64_t>(40, opts.prime_frames) : 40;
      const bool source_primed = submitter.submitted_frames() >= need || producer_done.load();
      const bool baseline_ok = !need_rms_baseline || rms_baseline_ready;
      const bool start_gate_ok = opts.start_gate_file.empty() ||
          ::access(opts.start_gate_file.c_str(), F_OK) == 0;
      if (source_primed && baseline_ok && start_gate_ok) {
        sink.start();
        sink_started = true;
        playback_started_ns = steady_ns();
        engine.setPlaybackIdle(false);
        engine.beginPlayback(playback_started_ns);
        control.set_playing(true);
        if (!loopback_enabled) {
          ready = true;
          ready_ns = playback_started_ns;
          emit_line("{\"event\":\"ready\",\"t_ns\":" + std::to_string(ready_ns) +
                    ",\"staged_frames\":" + std::to_string(submitter.staged_frames()) +
                    ",\"submitted_frames\":" + std::to_string(submitter.submitted_frames()) +
                    ",\"tone_dbfs\":null}");
        }
      }
      if (producer_error.load()) {
        exit_reason = "pcm_source_error";
        break;
      }
      if (!sink_started && need_rms_baseline && !rms_baseline_ready &&
          steady_ns() - t_start_ns > tone_deadline_ns) {
        tone_timeout_failed = true;
        exit_reason = "tone_not_observed";
        break;
      }
    }
    if (sink_started && !ready && steady_ns() - playback_started_ns > tone_deadline_ns) {
      tone_timeout_failed = true;
      exit_reason = "tone_not_observed";
      break;
    }

    // Control plane: accept new peers and service complete frames.
    if (server.listen_fd_ >= 0) {
      struct pollfd pfd{};
      pfd.fd = server.listen_fd_;
      pfd.events = POLLIN;
      if (::poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN)) server.accept_ready_clients();
    }
    for (std::size_t ci = 0; ci < server.clients_.size();) {
      auto& client = server.clients_[ci];
      struct pollfd pfd{};
      pfd.fd = client.fd;
      pfd.events = POLLIN;
      const int pr = ::poll(&pfd, 1, 0);
      bool keep = true;
      if (pr > 0 && (pfd.revents & (POLLIN | POLLHUP | POLLERR))) {
        keep = server.service_client(client, handle_message);
      }
      if (!keep) {
        server.erase_client(ci);
      } else {
        ++ci;
      }
    }

    // External loopback + capture-side gate.
    if (capture) {
      FrameHeader header{};
      std::array<std::uint8_t, diis::audio::kMaxPayloadBytes> payload{};
      std::size_t len = 0;
      while (capture->read_frame(header, payload.data(), payload.size(), len)) {
        const double rms_dbfs =
            diis::audio::pcm_rms_dbfs(payload.data(), len);
        const double tone_dbfs = diis::audio::tone_band_dbfs(
            payload.data(), len, 48000, 2, opts.tone_hz);
        std::string probes_json = "{";
        for (std::size_t pi = 0; pi < opts.probe_hz.size(); ++pi) {
          if (pi > 0) probes_json += ",";
          char key[32];
          std::snprintf(key, sizeof(key), "\"%.2f\"", opts.probe_hz[pi]);
          probes_json += key;
          probes_json += ":" + num(diis::audio::tone_band_dbfs(
                                      payload.data(), len, 48000, 2, opts.probe_hz[pi]),
                                  2);
        }
        probes_json += "}";

        if (loopback_out) {
          loopback_out << "{\"seq\":" << header.sequence
                       << ",\"t_ns\":" << header.monotonic_timestamp_ns
                       << ",\"gen\":" << header.generation
                       << ",\"disc\":" << (header.discontinuity ? "true" : "false")
                       << ",\"rms_dbfs\":" << num(rms_dbfs, 2)
                       << ",\"tone_dbfs\":" << num(tone_dbfs, 2)
                       << ",\"probes\":" << probes_json << "}\n";
        }
        if (wav.is_open()) wav.write(payload.data(), len);

        recent_tone.push_back(tone_dbfs);
        while (recent_tone.size() > 20) recent_tone.pop_front();
        recent_rms.push_back(rms_dbfs);
        while (recent_rms.size() > 20) recent_rms.pop_front();

        // Pre-playback broadband RMS baseline (ambient floor p50), collected
        // before the sink starts so TTS playback cannot contaminate it.
        // With the simulation start gate, ignore frames captured before the
        // driver confirms the own-stream relink has settled (otherwise frames
        // from the pre-relink default physical route can pollute the baseline).
        if (need_rms_baseline && !sink_started && !rms_baseline_ready) {
          const bool baseline_gate_ok = opts.start_gate_file.empty() ||
              ::access(opts.start_gate_file.c_str(), F_OK) == 0;
          if (baseline_gate_ok && !header.discontinuity && std::isfinite(rms_dbfs)) {
            rms_baseline_values.push_back(rms_dbfs);
            if (rms_baseline_values.size() >= opts.rms_baseline_frames) {
              auto sorted = rms_baseline_values;
              std::sort(sorted.begin(), sorted.end());
              const std::size_t n = sorted.size();
              rms_baseline_dbfs = (n % 2 == 1)
                                      ? sorted[n / 2]
                                      : 0.5 * (sorted[n / 2 - 1] + sorted[n / 2]);
              rms_baseline_ready = true;
              configure_silence_monitor(rms_baseline_dbfs);
            }
          }
        }

        if (sink_started && !ready) {
          if (!loopback_enabled) {
            ready = true;
            ready_ns = header.monotonic_timestamp_ns;
            emit_line("{\"event\":\"ready\",\"t_ns\":" + std::to_string(ready_ns) +
                      ",\"staged_frames\":" + std::to_string(submitter.staged_frames()) +
                      ",\"submitted_frames\":" + std::to_string(submitter.submitted_frames()) +
                      ",\"tone_dbfs\":null}");
          } else if (opts.ready_metric == "rms") {
            if (rms_baseline_ready &&
                rms_dbfs >= rms_baseline_dbfs + opts.rms_ready_delta_db) {
              ++rms_present_run;
              if (rms_present_run >= opts.rms_ready_frames) {
                ready = true;
                ready_ns = header.monotonic_timestamp_ns;
                ready_rms_dbfs = rms_dbfs;
                emit_line("{\"event\":\"ready\",\"t_ns\":" + std::to_string(ready_ns) +
                          ",\"staged_frames\":" + std::to_string(submitter.staged_frames()) +
                          ",\"submitted_frames\":" + std::to_string(submitter.submitted_frames()) +
                          ",\"rms_dbfs\":" + num(rms_dbfs, 2) +
                          ",\"rms_baseline_dbfs\":" + num(rms_baseline_dbfs, 2) + "}");
              }
            } else {
              rms_present_run = 0;
            }
          } else if (tone_dbfs >= opts.tone_present_dbfs) {
            ++tone_present_run;
            if (tone_present_run >= opts.tone_present_frames) {
              ready = true;
              ready_ns = header.monotonic_timestamp_ns;
              ready_tone_dbfs = tone_dbfs;
              emit_line("{\"event\":\"ready\",\"t_ns\":" + std::to_string(ready_ns) +
                        ",\"staged_frames\":" + std::to_string(submitter.staged_frames()) +
                        ",\"submitted_frames\":" + std::to_string(submitter.submitted_frames()) +
                        ",\"tone_dbfs\":" + num(tone_dbfs, 2) + "}");
            }
          } else {
            tone_present_run = 0;
          }
        }

        if (stop_accepted && header.monotonic_timestamp_ns >= accepted_ns) {
          if (!post_stop_first_tone_seen) {
            post_stop_first_tone_seen = true;
            post_stop_first_tone_dbfs = tone_dbfs;
          }
          post_stop_peak_tone_dbfs = std::max(post_stop_peak_tone_dbfs, tone_dbfs);
          if (!post_stop_first_rms_seen) {
            post_stop_first_rms_seen = true;
            post_stop_first_rms_dbfs = rms_dbfs;
          }
          post_stop_peak_rms_dbfs = std::max(post_stop_peak_rms_dbfs, rms_dbfs);
          const double silence_level =
              opts.silence_metric == "rms" ? rms_dbfs : tone_dbfs;
          const bool newly = silence_monitor &&
              silence_monitor->feed(header.monotonic_timestamp_ns, silence_level,
                                    header.discontinuity);
          if (newly && silence_monitor && !physical_silence_recorded) {
            const std::uint64_t obs_ns = silence_monitor->confirmed_ns();
            physical_silence_recorded = control.record_physical_silence(
                obs_ns, "external_loopback", gate, core, submitter.submitted_frames());
            engine.onPhysicalSilence(obs_ns);
            const auto events = control.drain_events();
            const auto snap = control.snapshot();
            for (const auto& ev : events) {
              ++event_seq;
              server.broadcast(event_envelope_json(ev, event_seq, snap));
            }
            emit_line("{\"event\":\"physical_silence\",\"t_ns\":" + std::to_string(obs_ns) +
                      ",\"onset_ns\":" + std::to_string(silence_monitor->onset_ns()) +
                      ",\"accepted_to_confirmed_ms\":" +
                      num(mono_ms(obs_ns - accepted_ns), 2) + "}");
            silence_exit_deadline_ns = steady_ns() + static_cast<std::uint64_t>(
                                                           opts.post_silence_ms * 1'000'000.0);
          }
        }

        // Capture-side barge-in evidence (logged every frame).
        AecAudioFrame cap;
        cap.header = header;
        cap.payload.assign(payload.data(), payload.data() + len);
        const auto result = engine.processCapture(cap, header.monotonic_timestamp_ns);
        control.set_aec_observation(diis::audio::to_string(result.observation.health),
                                    diis::audio::to_string(result.observation.near_end),
                                    result.observation.reference_gap,
                                    static_cast<std::uint32_t>(
                                        std::max<std::int64_t>(0, result.observation.reverse_generation)));
        control.set_barge_in_state(diis::audio::to_string(result.state_after));
        control.record_gate_decision(result.decision.interrupt,
                                     diis::audio::to_string(result.decision.reason));
        if (obs_out) {
          obs_out << "{\"t_ns\":" << header.monotonic_timestamp_ns
                  << ",\"seq\":" << header.sequence
                  << ",\"disc\":" << (header.discontinuity ? "true" : "false")
                  << ",\"health\":\"" << diis::audio::to_string(result.observation.health)
                  << "\",\"near_end\":\"" << diis::audio::to_string(result.observation.near_end)
                  << "\",\"reference_gap\":" << (result.observation.reference_gap ? "true" : "false")
                  << ",\"reverse_generation\":" << result.observation.reverse_generation
                  << ",\"near_end_duration_ms\":" << result.observation.near_end_duration_ms
                  << ",\"reason\":\"" << diis::audio::to_string(result.decision.reason)
                  << "\",\"interrupt\":" << (result.decision.interrupt ? "true" : "false")
                  << ",\"state_before\":\"" << diis::audio::to_string(result.state_before)
                  << "\",\"state_after\":\"" << diis::audio::to_string(result.state_after)
                  << "\",\"auto_stop_triggered\":"
                  << (result.auto_stop_triggered ? "true" : "false")
                  << ",\"energy_rms_dbfs\":" << num(engine.snapshot().energy_rms_dbfs, 2)
                  << ",\"energy_active\":" << (engine.snapshot().energy_active ? "true" : "false")
                  << "}\n";
        }
      }
      if (tone_timeout_failed) break;
    }

    // Periodic flushes keep the ledger bounded on long continuous runs.
    if (now - last_ledger_flush_ns >= 200'000'000ULL) {
      last_ledger_flush_ns = now;
      flush_ledger();
    }
    if (loopback_out && now - last_loopback_flush_ns >= 200'000'000ULL) {
      last_loopback_flush_ns = now;
      loopback_out.flush();
    }
    if (obs_out) obs_out.flush();

    if (stop_accepted) {
      const std::uint64_t check_now = steady_ns();
      if (physical_silence_recorded && check_now >= silence_exit_deadline_ns) {
        exit_reason = "silence_confirmed";
        break;
      }
      if (!physical_silence_recorded &&
          check_now - accepted_ns >= static_cast<std::uint64_t>(opts.silence_timeout_ms * 1'000'000.0)) {
        silence_timeout_failed = true;
        exit_reason = "silence_timeout";
        break;
      }
      if (!loopback_enabled && check_now - accepted_ns >= 100'000'000ULL) {
        exit_reason = "silence_unmeasured";
        break;
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }

  if (g_abort.load()) exit_reason = "signal";

  // ---- teardown ----
  producer_stop.store(true);
  submitter.signal_stop();
  producer.join();
  tap.detach();
  if (capture) capture->close();
  sink.stop();
  sink.close();
  flush_ledger();
  if (ledger_out) {
    const std::uint64_t submitted = submitter.submitted_frames();
    const std::uint64_t written = core.output_frames();
    const std::uint64_t stale = core.discarded_stale_frames();
    const std::uint64_t unwritten = core.discarded_unwritten();
    const bool identity_ok = submitted == written + stale + unwritten;
    ledger_out << "{\"kind\":\"cutoff_summary\",\"submitted_frames\":" << submitted
               << ",\"written_frames\":" << written
               << ",\"discarded_stale_frames\":" << stale
               << ",\"discarded_unwritten\":" << unwritten
               << ",\"drain_zero_frames\":" << core.drain_zero_frames()
               << ",\"drain_complete_ns\":" << core.drain_complete_ns()
               << ",\"ledger_identity_ok\":" << (identity_ok ? "true" : "false")
               << "}\n";
    ledger_out.flush();
    ledger_out.close();
  }
  if (loopback_out) {
    loopback_out.flush();
    loopback_out.close();
  }
  if (obs_out) {
    obs_out.flush();
    obs_out.close();
  }
  wav.close();
  server.close_all();

  const double seconds = std::chrono::duration<double>(Clock::now() - t_start).count();
  const auto snap = control.snapshot();
  const auto eng = engine.snapshot();
  const std::uint64_t submitted = submitter.submitted_frames();
  const std::uint64_t written = core.output_frames();
  const std::uint64_t stale = core.discarded_stale_frames();
  const std::uint64_t unwritten = core.discarded_unwritten();
  const bool identity_ok = submitted == written + stale + unwritten;
  const bool silence_confirmed = silence_monitor && silence_monitor->confirmed();
  const std::uint64_t silence_ns =
      silence_confirmed ? silence_monitor->confirmed_ns() : 0;
  const std::uint64_t silence_onset_ns =
      silence_confirmed ? silence_monitor->onset_ns() : 0;

  std::ostringstream js;
  js << "{\"scenario\":\"barge_in_harness\""
     << ",\"mode\":\"" << opts.mode << "\""
     << ",\"aec\":\"" << opts.aec << "\""
     << ",\"aec_provider\":\"" << json_escape(provider->id()) << "\""
     << ",\"target_node\":\"" << json_escape(opts.sink_node) << "\""
     << ",\"capture_source\":\"" << json_escape(opts.capture_source) << "\""
     << ",\"loopback_enabled\":" << (loopback_enabled ? "true" : "false")
     << ",\"cutoff_enabled\":" << (!opts.no_cutoff ? "true" : "false")
     << ",\"source\":\"" << (opts.pcm_path.empty() ? "tone" : "pcm") << "\""
     << ",\"pcm_looped\":"
     << (opts.pcm_path.empty() ? "false" : (pcm_source.looped() ? "true" : "false"))
     << ",\"pcm_samples\":" << (opts.pcm_path.empty() ? 0ULL : pcm_source.sample_count())
     << ",\"ready_metric\":\""
     << (opts.ready_metric == "rms" ? "broadband_rms" : "tone") << "\""
     << ",\"silence_metric\":\""
     << (opts.silence_metric == "rms" ? "broadband_rms" : "tone") << "\""
     << ",\"rms_baseline_dbfs\":" << num(rms_baseline_dbfs, 2)
     << ",\"rms_baseline_frames\":" << opts.rms_baseline_frames
     << ",\"rms_ready_delta_db\":" << num(opts.rms_ready_delta_db, 2)
     << ",\"rms_ready_frames\":" << opts.rms_ready_frames
     << ",\"rms_silence_delta_db\":" << num(opts.rms_silence_delta_db, 2)
     << ",\"tone_hz\":" << num(opts.tone_hz, 2)
     << ",\"tone_level\":" << num(opts.tone_level, 4)
     << ",\"silence_threshold_dbfs\":" << num(opts.silence_threshold_dbfs, 2)
     << ",\"silence_hold_ms\":" << opts.silence_hold_ms
     << ",\"tone_present_dbfs\":" << num(opts.tone_present_dbfs, 2)
     << ",\"tuning\":{\"min_near_end_ms\":" << opts.min_near_end_ms
     << ",\"energy_enter_dbfs\":" << num(opts.energy_enter_dbfs, 2)
     << ",\"energy_exit_dbfs\":" << num(opts.energy_exit_dbfs, 2)
     << ",\"gap_max_missing_frames\":" << opts.gap_max_missing_frames << "}"
     << ",\"prime_frames_requested\":" << (opts.mode == "prime" ? opts.prime_frames : 0)
     << ",\"seconds\":" << num(seconds, 3)
     << ",\"exit\":\"" << exit_reason << "\""
     << ",\"playback_started_ns\":" << playback_started_ns
     << ",\"ready\":" << (ready ? "true" : "false")
     << ",\"ready_ns\":" << ready_ns
     << ",\"ready_tone_dbfs\":" << num(ready_tone_dbfs, 2)
     << ",\"ready_rms_dbfs\":" << num(ready_rms_dbfs, 2)
     << ",\"stop_accepted\":" << (stop_accepted ? "true" : "false")
     << ",\"stop_source\":\"" << json_escape(stop_source) << "\""
     << ",\"accepted_ns\":" << accepted_ns
     << ",\"staged_at_stop\":" << staged_at_stop
     << ",\"pre_stop_tone_max_dbfs\":" << num(pre_stop_tone_max_dbfs, 2)
     << ",\"post_stop_first_tone_dbfs\":" << num(post_stop_first_tone_dbfs, 2)
     << ",\"post_stop_peak_tone_dbfs\":" << num(post_stop_peak_tone_dbfs, 2)
     << ",\"pre_stop_rms_max_dbfs\":" << num(pre_stop_rms_max_dbfs, 2)
     << ",\"post_stop_first_rms_dbfs\":" << num(post_stop_first_rms_dbfs, 2)
     << ",\"post_stop_peak_rms_dbfs\":" << num(post_stop_peak_rms_dbfs, 2)
     << ",\"physical_silence_recorded\":" << (physical_silence_recorded ? "true" : "false")
     << ",\"silence_onset_ns\":" << silence_onset_ns
     << ",\"silence_confirmed_ns\":" << silence_ns
     << ",\"accepted_to_silence_onset_ms\":"
     << (silence_ns > 0 ? num(mono_ms(silence_onset_ns - accepted_ns), 2) : "null")
     << ",\"accepted_to_silence_confirmed_ms\":"
     << (silence_ns > 0 ? num(mono_ms(silence_ns - accepted_ns), 2) : "null")
     << ",\"silence_quiet_frames\":" << (silence_monitor ? silence_monitor->quiet_frames() : 0)
     << ",\"silence_breaks\":" << (silence_monitor ? silence_monitor->breaks() : 0)
     << ",\"submitted_frames\":" << submitted
     << ",\"submitted_samples\":" << submitter.submitted_samples()
     << ",\"written_frames\":" << written
     << ",\"output_samples\":" << core.output_samples()
     << ",\"discarded_stale_frames\":" << stale
     << ",\"discarded_unwritten\":" << unwritten
     << ",\"drain_zero_frames\":" << core.drain_zero_frames()
     << ",\"drain_complete_ns\":" << core.drain_complete_ns()
     << ",\"drain_complete\":" << (gate.drain_complete() ? "true" : "false")
     << ",\"ledger_identity_ok\":" << (identity_ok ? "true" : "false")
     << ",\"submitted_samples_at_stop\":"
     << (snap.stop_receipt.has_value() ? std::to_string(snap.stop_receipt->submitted_frontier) : "null")
     << ",\"peak_staged_frames\":" << submitter.peak_staged_frames()
     << ",\"ring_dropped\":" << submitter.ring_dropped()
     << ",\"underrun_frames\":" << core.underrun_frames()
     << ",\"startup_zero_frames\":" << core.startup_zero_frames()
     << ",\"tail_zero_frames\":" << core.tail_zero_frames()
     << ",\"ledger_overflow\":" << core.ledger_overflow()
     << ",\"stop_requests\":" << controller.stop_requests()
     << ",\"stop_transitions\":" << controller.stop_transitions()
     << ",\"stop_state\":\"" << (controller.stop_state() == diis::audio::StopState::StopAccepted ? "StopAccepted" : "Running") << "\""
     << ",\"capture_frames\":" << (capture ? capture->frames_emitted() : 0)
     << ",\"capture_generation\":" << (capture ? capture->generation() : 0)
     << ",\"capture_xrun\":" << (capture ? capture->xrun_count() : 0)
     << ",\"capture_reconnect\":" << (capture ? capture->reconnect_count() : 0)
     << ",\"sink_process_cycles\":" << sink.process_cycles()
     << ",\"engine\":{\"state\":\"" << diis::audio::to_string(eng.state)
     << "\",\"playing\":" << (eng.playing ? "true" : "false")
     << ",\"frames_processed\":" << eng.frames_processed
     << ",\"auto_stops\":" << eng.auto_stops
     << ",\"explicit_stops\":" << eng.explicit_stops
     << ",\"physical_silences\":" << eng.physical_silences
     << ",\"candidate_timeout_warnings\":" << eng.candidate_timeout_warnings
     << ",\"rejected_transitions\":" << eng.rejected_transitions
     << ",\"reference_frames_forwarded\":" << eng.reference_frames_forwarded
     << ",\"transition_count\":" << eng.transition_count
     << ",\"aec_health\":\"" << diis::audio::to_string(eng.observation.health)
     << "\",\"near_end\":\"" << diis::audio::to_string(eng.observation.near_end)
     << "\",\"reference_gap\":" << (eng.observation.reference_gap ? "true" : "false")
     << ",\"reverse_generation\":" << eng.observation.reverse_generation
     << ",\"near_end_duration_ms\":" << eng.observation.near_end_duration_ms
     << ",\"decision_reason\":\"" << diis::audio::to_string(eng.decision.reason)
     << "\",\"decision_interrupt\":" << (eng.decision.interrupt ? "true" : "false")
     << ",\"energy_rms_dbfs\":" << num(eng.energy_rms_dbfs, 2)
     << ",\"energy_active\":" << (eng.energy_active ? "true" : "false")
     << ",\"gap_episodes\":" << eng.gap_episodes << "}"
     << ",\"control\":{\"has_session\":" << (snap.has_session ? "true" : "false")
     << ",\"playing\":" << (snap.playing ? "true" : "false")
     << ",\"playback_tx_id\":\"" << json_escape(snap.playback_tx_id) << "\""
     << ",\"aec_health\":\"" << json_escape(snap.aec_health) << "\""
     << ",\"near_end\":\"" << json_escape(snap.near_end) << "\""
     << ",\"gate_reason\":\"" << json_escape(snap.gate_reason) << "\""
     << ",\"last_interrupt\":" << (snap.last_interrupt ? "true" : "false")
     << ",\"barge_in_state\":\"" << json_escape(snap.barge_in_state) << "\""
     << ",\"reason_counts\":{";
  const auto& stat_reason_names = diis::audio::barge_in_reason_names();
  for (std::size_t i = 0; i < stat_reason_names.size(); ++i) {
    if (i > 0) js << ",";
    js << "\"" << json_escape(stat_reason_names[i]) << "\":" << snap.reason_counts[i];
  }
  js << "}"
     << ",\"last_stop_source\":";
  if (snap.last_stop_source.has_value()) js << "\"" << json_escape(*snap.last_stop_source) << "\"";
  else js << "null";
  js << ",\"stop_receipt\":";
  if (snap.stop_receipt.has_value()) js << receipt_json(*snap.stop_receipt);
  else js << "null";
  js << ",\"physical_silence\":";
  if (snap.physical_silence.has_value()) js << physical_silence_json(*snap.physical_silence);
  else js << "null";
  js << "}}";

  const std::string json = js.str();
  std::ofstream stats(opts.stats, std::ios::trunc);
  stats << json << "\n";
  stats.flush();
  std::printf("%s\n", json.c_str());
  std::fflush(stdout);

  if (tone_timeout_failed || silence_timeout_failed) return 5;
  if (exit_reason == "no_stop_timeout" || exit_reason == "max_time") return 6;
  if (exit_reason == "signal") return 7;
  if (exit_reason == "silence_unmeasured") return 5;
  if (exit_reason == "pcm_source_error") return 8;
  return 0;
}
