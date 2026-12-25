// E4 capture harness for the real PipeWire backend (T8a/T8b/T9).
// Emits one JSON line per frame plus periodic diagnostics to --report so the
// T8b acceptance script can compute TEST-AUD-001/002/004/005 metrics without
// guessing. Raw PCM never leaves the process; only descriptors are logged.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "capture_pipeline.h"
#include "constants.h"
#include "frame_ring.h"
#include "pipewire_device_backend.h"

namespace {

using Clock = std::chrono::steady_clock;

struct Options {
  std::string node;
  std::string report;
  double seconds = 10.0;
  std::string profile = "V_virtual_pipewire";
};

bool parse_args(int argc, char** argv, Options& opts) {
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--node" && i + 1 < argc) {
      opts.node = argv[++i];
    } else if (arg == "--report" && i + 1 < argc) {
      opts.report = argv[++i];
    } else if (arg == "--seconds" && i + 1 < argc) {
      opts.seconds = std::atof(argv[++i]);
    } else if (arg == "--profile" && i + 1 < argc) {
      opts.profile = argv[++i];
    } else {
      std::fprintf(stderr, "unknown or incomplete arg: %s\n", arg.c_str());
      return false;
    }
  }
  return !opts.node.empty() && !opts.report.empty() && opts.seconds > 0;
}

const char* state_name(diis::audio::DeviceState s) {
  switch (s) {
    case diis::audio::DeviceState::Closed: return "Closed";
    case diis::audio::DeviceState::Opening: return "Opening";
    case diis::audio::DeviceState::Capturing: return "Capturing";
    case diis::audio::DeviceState::Recovering: return "Recovering";
    case diis::audio::DeviceState::Failed: return "Failed";
  }
  return "Unknown";
}

}  // namespace

int main(int argc, char** argv) {
  Options opts;
  if (!parse_args(argc, argv, opts)) {
    std::fprintf(stderr,
                 "usage: diis_pipewire_capture_cli --node <node.name> "
                 "--report <path.jsonl> [--seconds N] [--profile V_virtual_pipewire|U_physical_usb]\n");
    return 2;
  }

  std::ofstream out(opts.report, std::ios::trunc);
  if (!out) {
    std::fprintf(stderr, "failed to open report: %s\n", opts.report.c_str());
    return 2;
  }
  out << "{\"event\":\"start\",\"node\":\"" << opts.node
      << "\",\"profile\":\"" << opts.profile << "\"}\n";

  diis::audio::PipeWireBackendConfig cfg;
  cfg.target_node_name = opts.node;
  diis::audio::PipeWireDeviceBackend backend(cfg);
  if (!backend.open()) {
    std::fprintf(stderr, "backend.open failed for node %s\n", opts.node.c_str());
    return 3;
  }

  const std::size_t region_bytes = diis::audio::FrameRing::required_bytes(
      diis::audio::kCaptureRingFrames);
  std::vector<std::uint8_t> region(region_bytes);
  diis::audio::FrameRing::init_region(region.data(), diis::audio::kCaptureRingFrames);
  diis::audio::FrameRing ring(region.data(), diis::audio::kCaptureRingFrames);
  diis::audio::CapturePipeline pipeline(backend, ring);

  const auto start = Clock::now();
  auto last_diag = start;
  std::uint64_t frames = 0;
  std::uint64_t discontinuities = 0;
  std::uint64_t last_generation = 0;
  std::uint8_t payload[diis::audio::kMaxPayloadBytes];

  while (true) {
    const double elapsed = std::chrono::duration<double>(Clock::now() - start).count();
    if (elapsed >= opts.seconds) break;

    // Drain everything the backend currently has, then consume the ring.
    while (pipeline.pump_once()) {
    }
    diis::audio::FrameHeader header{};
    std::size_t len = 0;
    while (pipeline.pop(header, payload, sizeof(payload), len)) {
      ++frames;
      if (header.discontinuity) ++discontinuities;
      out << "{\"event\":\"frame\",\"t\":\"" << elapsed
          << "\",\"gen\":" << header.generation
          << ",\"seq\":" << header.sequence
          << ",\"start\":" << header.start_sample
          << ",\"end\":" << header.end_sample
          << ",\"ts_ns\":" << header.monotonic_timestamp_ns
          << ",\"disc\":" << (header.discontinuity ? "true" : "false")
          << ",\"bytes\":" << header.payload_bytes << "}\n";
      if (header.generation < last_generation) {
        out << "{\"event\":\"old_generation_accepted\",\"gen\":" << header.generation
            << ",\"last_gen\":" << last_generation << "}\n";
      }
      last_generation = header.generation;
    }

    if (Clock::now() - last_diag >= std::chrono::milliseconds(200)) {
      last_diag = Clock::now();
      out << "{\"event\":\"diag\",\"t\":\"" << elapsed
          << "\",\"state\":\"" << state_name(backend.state())
          << "\",\"gen\":" << backend.generation()
          << ",\"xrun\":" << backend.xrun_count()
          << ",\"reconnect\":" << backend.reconnect_count()
          << ",\"emitted\":" << backend.frames_emitted()
          << ",\"dropped\":" << pipeline.dropped() << "}\n";
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }

  const double total = std::chrono::duration<double>(Clock::now() - start).count();
  out << "{\"event\":\"summary\",\"seconds\":\"" << total
      << "\",\"frames\":" << frames
      << ",\"discontinuities\":" << discontinuities
      << ",\"gen\":" << backend.generation()
      << ",\"xrun\":" << backend.xrun_count()
      << ",\"reconnect\":" << backend.reconnect_count()
      << ",\"emitted\":" << backend.frames_emitted()
      << ",\"dropped\":" << pipeline.dropped() << "}\n";
  out.flush();
  backend.close();

  std::printf("{\"seconds\":\"%.3f\",\"frames\":%llu,\"discontinuities\":%llu,"
              "\"gen\":%llu,\"xrun\":%llu,\"reconnect\":%llu,\"dropped\":%llu}\n",
              total, static_cast<unsigned long long>(frames),
              static_cast<unsigned long long>(discontinuities),
              static_cast<unsigned long long>(backend.generation()),
              static_cast<unsigned long long>(backend.xrun_count()),
              static_cast<unsigned long long>(backend.reconnect_count()),
              static_cast<unsigned long long>(pipeline.dropped()));
  return 0;
}
