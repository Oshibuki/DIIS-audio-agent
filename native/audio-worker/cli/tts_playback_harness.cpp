// diis-tts-playback-harness (docs/20 §播放验收链路, issue #62).
//
// Standalone native playback driver for the P5 E4 chain: reads length-prefixed
// binary PCM chunks from stdin, converts them on the C++ side to 48 kHz /
// 2-channel S16LE 10 ms frames (16k input reuses the service-exit
// OutputResampler bit-identically; 24k uses a deterministic integer x2 ramp;
// mono duplicates to stereo), gates submissions behind the 200-frame (2.0 s)
// logical waterline (BackpressureSubmitter), hands frames to the frozen P3
// PlaybackController -> staging FrameRing, and plays them through
// PipeWirePlaybackSink (PW_DIRECTION_OUTPUT bound to a runtime-queried Sink
// node.name).
//
// stdin chunk framing (little-endian):
//   u32 pcm_bytes | u32 generation | pcm_bytes payload (s16le, --rate/--channels)
// `generation == 0` keeps the current playback generation; a greater value
// bumps it monotonically (segment switch / cancellation isolation: frames
// already queued under an older generation are dropped at the sink and
// counted, never written to the device); a lower value rejects the whole
// chunk (discarded_stale_chunks).
//
// Exit: clean EOF drains the ring while the device keeps consuming;
// --explicit-stop-on-eof additionally runs the terminal
// PlaybackController::explicit_stop() path and honestly records the
// StopAccepted time, residual staged frames and post-stop drain (Stop
// Accepted != Physical Silence). SIGINT/SIGTERM release gated waits via the
// submitter stop signal — no deadlock, no drop-oldest, never a blocking read
// without a stop check.
//
// Outputs: --stats JSON (peak staged frames / ring dropped / underruns /
// backpressure events / submitted-consumed frontiers + violations / stale
// discards / ledger overflow), --ledger JSONL (per-frame pw_stream output
// ledger: generation, sequence, write-cursor sample span, submit-side
// timestamp, write-out steady-clock stamp), and the same stats
// JSON on stdout.
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <errno.h>
#include <poll.h>
#include <unistd.h>

#include "constants.h"
#include "frame_ring.h"
#include "pipewire_playback_sink.h"
#include "playback_controller.h"
#include "playback_driver.h"
#include "resampler.h"  // diis::tts::OutputResampler (read-only reuse, #61 TU)

namespace {

using Clock = std::chrono::steady_clock;
std::atomic<bool> g_abort{false};

void on_signal(int) { g_abort.store(true); }

std::uint64_t steady_ns() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch())
          .count());
}

struct Options {
  std::string node;
  std::string stats;
  std::string ledger;
  std::string frontier_log;
  std::string scenario = "default";
  std::uint32_t rate = 16000;
  std::uint16_t channels = 1;
  double max_seconds = 120.0;
  double drain_timeout_s = 10.0;
  bool explicit_stop_on_eof = false;
};

bool parse_args(int argc, char** argv, Options& opts) {
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto next = [&](std::string& dst) {
      if (i + 1 >= argc) return false;
      dst = argv[++i];
      return true;
    };
    if (arg == "--node") {
      if (!next(opts.node)) return false;
    } else if (arg == "--stats") {
      if (!next(opts.stats)) return false;
    } else if (arg == "--ledger") {
      if (!next(opts.ledger)) return false;
    } else if (arg == "--frontier-log") {
      if (!next(opts.frontier_log)) return false;
    } else if (arg == "--scenario") {
      if (!next(opts.scenario)) return false;
    } else if (arg == "--rate") {
      std::string v;
      if (!next(v)) return false;
      opts.rate = static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
    } else if (arg == "--channels") {
      std::string v;
      if (!next(v)) return false;
      opts.channels = static_cast<std::uint16_t>(std::strtoul(v.c_str(), nullptr, 10));
    } else if (arg == "--max-seconds") {
      std::string v;
      if (!next(v)) return false;
      opts.max_seconds = std::atof(v.c_str());
    } else if (arg == "--drain-timeout") {
      std::string v;
      if (!next(v)) return false;
      opts.drain_timeout_s = std::atof(v.c_str());
    } else if (arg == "--explicit-stop-on-eof") {
      opts.explicit_stop_on_eof = true;
    } else {
      std::fprintf(stderr, "unknown or incomplete arg: %s\n", arg.c_str());
      return false;
    }
  }
  if (opts.node.empty() || opts.stats.empty() || opts.max_seconds <= 0) return false;
  // Supported input geometries: service output is mono at 16/24/48k; a raw
  // 48k stereo stream may also be piped (self-test convenience).
  if (opts.channels == 1 &&
      (opts.rate == 16000 || opts.rate == 24000 || opts.rate == 48000)) {
    return true;
  }
  if (opts.channels == 2 && opts.rate == 48000) return true;
  std::fprintf(stderr,
               "unsupported input format: %u Hz x %u ch (need mono 16/24/48k"
               " or stereo 48k)\n",
               opts.rate, opts.channels);
  return false;
}

void usage() {
  std::fprintf(stderr,
               "usage: diis_tts_playback_harness --node <sink.node.name> --stats <path>"
               " [--ledger <path>] [--frontier-log <path>]"
               " [--rate 16000|24000|48000] [--channels 1|2]"
               " [--scenario <label>] [--max-seconds S] [--drain-timeout S]"
               " [--explicit-stop-on-eof]\n"
               "reads little-endian {u32 pcm_bytes,u32 generation}+payload chunks"
               " on stdin\n");
}

// Reads exactly n bytes; poll() bounds each wait so an abort signal can always
// release the producer from a stalled stdin (never a permanent block).
bool read_exact(int fd, void* p, std::size_t n, bool& eof) {
  eof = false;
  auto* dst = static_cast<std::uint8_t*>(p);
  std::size_t got = 0;
  while (got < n) {
    struct pollfd pfd{};
    pfd.fd = fd;
    pfd.events = POLLIN;
    int pr;
    do {
      pr = ::poll(&pfd, 1, 50);
    } while (pr < 0 && errno == EINTR);
    if (pr == 0) {
      if (g_abort.load()) return false;
      continue;
    }
    if (pr < 0) return false;
    const ssize_t r = ::read(fd, dst + got, n - got);
    if (r == 0) {
      eof = true;
      return false;
    }
    if (r < 0) {
      if (errno == EINTR) continue;
      return false;
    }
    got += static_cast<std::size_t>(r);
  }
  return true;
}

bool read_u32_le(int fd, std::uint32_t& v, bool& eof) {
  std::uint8_t b[4];
  if (!read_exact(fd, b, 4, eof)) return false;
  v = static_cast<std::uint32_t>(b[0]) | (static_cast<std::uint32_t>(b[1]) << 8) |
      (static_cast<std::uint32_t>(b[2]) << 16) | (static_cast<std::uint32_t>(b[3]) << 24);
  return true;
}

std::int16_t clamp16(std::int32_t v) {
  if (v > 32767) return 32767;
  if (v < -32768) return -32768;
  return static_cast<std::int16_t>(v);
}

void append_sample(std::vector<std::uint8_t>& out, std::int16_t l, std::int16_t r) {
  const auto* lp = reinterpret_cast<const std::uint8_t*>(&l);
  const auto* rp = reinterpret_cast<const std::uint8_t*>(&r);
  out.insert(out.end(), lp, lp + 2);
  out.insert(out.end(), rp, rp + 2);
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

  std::vector<std::uint8_t> region(
      diis::audio::FrameRing::required_bytes(diis::audio::kPlaybackRingFrames));
  diis::audio::FrameRing::init_region(region.data(), diis::audio::kPlaybackRingFrames);
  diis::audio::FrameRing staging(region.data(), diis::audio::kPlaybackRingFrames);
  diis::audio::PlaybackController controller(staging);
  std::atomic<std::uint64_t> playback_generation{1};
  diis::audio::BackpressureSubmitter submitter(controller, staging, playback_generation);
  diis::audio::PlaybackSinkCore core(staging, playback_generation);

  diis::audio::PipeWirePlaybackSinkConfig cfg;
  cfg.target_node_name = opts.node;
  cfg.sample_rate = static_cast<std::uint32_t>(diis::audio::kSampleRate);
  cfg.channels = static_cast<std::uint16_t>(diis::audio::kChannels);
  diis::audio::PipeWirePlaybackSink sink(cfg, core);
  if (!sink.open()) {
    std::fprintf(stderr, "pipewire playback sink open failed (node=%s)\n",
                 opts.node.c_str());
    return 3;
  }

  // ---- conversion state (producer thread only) ----
  diis::tts::OutputResampler resampler;
  const bool service_upsample = (opts.rate == 16000 && opts.channels == 1);
  if (service_upsample) {
    std::string err;
    if (!resampler.configure(48000, &err)) {
      std::fprintf(stderr, "resampler configure failed: %s\n", err.c_str());
      return 3;
    }
  }
  std::vector<std::uint8_t> assembly;  // interleaved 48k stereo bytes < one frame
  std::int16_t pend24 = 0;             // 24k x2: sample whose partner is not yet known
  bool have24 = false;
  std::uint64_t chunks = 0, stale_chunks = 0, generation_bumps = 0, submit_retries = 0;
  std::uint64_t tail_frames_submitted = 0;
  bool eof_seen = false, sink_lost_recorded = false;
  std::uint64_t stop_accepted_ns = 0, emitted_after_stop = 0, staged_at_stop = 0,
               stale_after_stop = 0;
  bool stop_accepted = false;

  auto submit_gated = [&](const void* data, std::size_t bytes, bool count_tail) {
    while (!g_abort.load()) {
      // Short budgets keep the ring topped up between device cycles; a held
      // frame is retried, never dropped.
      const auto r = submitter.submit_frame(data, bytes, std::chrono::milliseconds(20));
      if (r == diis::audio::SubmitResult::Submitted) {
        if (count_tail) ++tail_frames_submitted;
        return;
      }
      if (r == diis::audio::SubmitResult::TimedOut) {
        ++submit_retries;
        continue;  // waterline gate held it; never dropped, retried
      }
      return;  // Stopped / Invalid
    }
  };

  auto flush_frames = [&](bool final_flush) {
    while (assembly.size() >= diis::audio::kFramePayloadBytes) {
      submit_gated(assembly.data(), diis::audio::kFramePayloadBytes, false);
      assembly.erase(assembly.begin(),
                     assembly.begin() + static_cast<std::ptrdiff_t>(diis::audio::kFramePayloadBytes));
    }
    if (final_flush && !assembly.empty()) {
      // Honest short tail frame (partial 10 ms window), no zero padding: the
      // emitted sample count stays exact for duration accounting.
      submit_gated(assembly.data(), assembly.size(), true);
      assembly.clear();
    }
  };

  // Any 48k mono sample stream -> interleaved stereo + frame slicing.
  auto push_mono48 = [&](const std::int16_t* samples, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) append_sample(assembly, samples[i], samples[i]);
    flush_frames(false);
  };

  // rate 24k (mono or stereo): deterministic integer x2 — out[2i]=in[i],
  // out[2i+1]=(in[i]+in[i+1]+1)>>1, partner deferred across chunk boundaries.
  auto upsample24 = [&](const std::int16_t* in, std::size_t samples, bool final_flush) {
    // 24k is mono-only (stereo input is restricted to 48k by arg validation).
    for (std::size_t i = 0; i < samples; ++i) {
      if (have24) {
        const std::int16_t mid = clamp16(
            (static_cast<std::int32_t>(pend24) + in[i] + 1) / 2);
        append_sample(assembly, pend24, pend24);
        append_sample(assembly, mid, mid);
      }
      pend24 = in[i];
      have24 = true;
    }
    if (final_flush && have24) {
      const std::int16_t mid = clamp16((static_cast<std::int32_t>(pend24) + 1) / 2);
      append_sample(assembly, pend24, pend24);
      append_sample(assembly, mid, mid);
      pend24 = 0;
      have24 = false;
    }
    flush_frames(false);
  };

  // ---- producer thread: stdin -> convert -> gated submit ----
  std::thread producer([&] {
    bool eof = false, terminal = false;
    while (!g_abort.load()) {
      std::uint32_t len = 0, gen = 0;
      if (!read_u32_le(STDIN_FILENO, len, eof)) {
        terminal = true;
        break;
      }
      if (!read_u32_le(STDIN_FILENO, gen, eof)) {
        terminal = true;
        break;
      }
      if (len == 0 || len % 2 != 0 || len > (1u << 20) ||
          (opts.channels == 2 && len % 4 != 0)) {
        std::fprintf(stderr, "bad chunk length %u\n", len);
        break;
      }
      std::vector<std::int16_t> pcm(len / 2);
      if (!read_exact(STDIN_FILENO, pcm.data(), len, eof)) {
        terminal = true;
        break;
      }
      ++chunks;
      if (gen != 0) {
        const std::uint64_t cur = playback_generation.load(std::memory_order_acquire);
        if (gen > cur) {
          playback_generation.store(gen, std::memory_order_release);
          ++generation_bumps;
        } else if (gen < cur) {
          ++stale_chunks;  // late old-instance PCM: rejected wholesale
          continue;
        }
      }
      if (!sink_lost_recorded && !sink.target_present()) sink_lost_recorded = true;

      if (service_upsample) {
        const auto out = resampler.process(pcm.data(), pcm.size());
        push_mono48(out.data(), out.size());
      } else if (opts.rate == 24000) {
        upsample24(pcm.data(), pcm.size(), false);
      } else if (opts.channels == 1) {  // 48k mono
        push_mono48(pcm.data(), pcm.size());
      } else {  // 48k stereo passthrough
        for (std::size_t s = 0; s + 2 <= pcm.size(); s += 2)
          append_sample(assembly, pcm[s], pcm[s + 1]);
        flush_frames(false);
      }
    }
    // Producer finished (stdin EOF or malformed chunk; not abort): flush the
    // resampler tails so sample counts stay exact, then declare end-of-stream
    // at the precise handover-complete instant — from here the device's last
    // partial quantum is stream-end padding (tail_zero_frames), not a
    // mid-stream underrun. eof_seen only now, so the main drain/stop path
    // never races the final submissions.
    if (!g_abort.load()) {
      if (service_upsample) {
        const auto out = resampler.finish();
        push_mono48(out.data(), out.size());
      } else if (opts.rate == 24000) {
        upsample24(nullptr, 0, true);
      }
      flush_frames(true);
      core.set_end_of_stream();
      if (terminal) eof_seen = true;
    }
  });

  // ---- main thread: activate sink once primed, sample frontiers, ledger ----
  std::ofstream ledger_out(opts.ledger, std::ios::trunc);
  // TEST-TTS-004 (issue #64): export every periodic frontier sample as a JSONL
  // row so the continuous-sampling evidence is machine-readable, not derived
  // from the end-of-run counters alone.
  std::ofstream frontier_out(opts.frontier_log, std::ios::trunc);
  diis::audio::FrontierMonitor frontier;
  auto last_ledger_flush = Clock::now();
  bool sink_started = false;
  const char* exit_reason = "drain";

  auto flush_ledger = [&]() {
    if (!ledger_out) return;
    for (const auto& e : core.drain_ledger()) {
      ledger_out << "{\"gen\":" << e.generation << ",\"seq\":" << e.sequence
                 << ",\"start\":" << e.start_sample << ",\"end\":" << e.end_sample
                 << ",\"ts_ns\":" << e.timestamp_ns << ",\"wts_ns\":" << e.written_ns
                 << ",\"bytes\":" << e.bytes << "}\n";
    }
    ledger_out.flush();
  };

  while (true) {
    const double elapsed = std::chrono::duration<double>(Clock::now() - t_start).count();
    // Prime the staging ring with a device-cycle worth of audio before
    // activating the stream: a PW_DIRECTION_OUTPUT stream asks for one whole
    // quantum per process cycle, and on a large-quantum sink activating with
    // a single 10 ms frame booked dozens of spurious startup underruns.
    constexpr std::uint64_t kPrimeFrames = 40;  // 400 ms >= typical quantum
    if (!sink_started && (submitter.staged_frames() >= kPrimeFrames || eof_seen ||
                          g_abort.load())) {
      sink.start();
      sink_started = true;
    }
    const std::uint64_t frontier_submitted = submitter.submitted_samples();
    const std::uint64_t frontier_consumed = core.output_samples();
    frontier.sample(frontier_submitted, frontier_consumed);
    if (frontier_out) {
      const double t_ms =
          std::chrono::duration<double, std::milli>(Clock::now() - t_start).count();
      frontier_out << "{\"t_ms\":" << static_cast<std::uint64_t>(t_ms)
                   << ",\"submitted_samples\":" << frontier_submitted
                   << ",\"consumed_samples\":" << frontier_consumed
                   << ",\"staged_frames\":" << submitter.staged_frames()
                   << ",\"violations\":" << frontier.violations() << "}\n";
    }
    if (Clock::now() - last_ledger_flush >= std::chrono::milliseconds(500)) {
      last_ledger_flush = Clock::now();
      flush_ledger();
      frontier_out.flush();
    }

    if (eof_seen || g_abort.load() || elapsed >= opts.max_seconds) {
      if (g_abort.load()) exit_reason = "signal";
      else if (eof_seen) exit_reason = "eof";
      else exit_reason = "max_time";
      const auto drain_deadline =
          Clock::now() + std::chrono::duration<double>(opts.drain_timeout_s);
      // On the abort/max_time paths the producer never reached its own EOS
      // mark; this session is ending, so remaining zero-fills are shutdown
      // padding (tail_zero_frames), not mid-stream underruns. (Idempotent on
      // the eof path, where the producer already marked EOS at handover.)
      core.set_end_of_stream();
      if ((opts.explicit_stop_on_eof || g_abort.load()) && !stop_accepted) {
        // Terminal session stop: record Stop Accepted honestly, then let the
        // device drain what is staged (Stop Accepted != Physical Silence).
        staged_at_stop = submitter.staged_frames();
        const std::uint64_t emitted_before = core.output_frames();
        const std::uint64_t stale_before = core.discarded_stale_frames();
        controller.explicit_stop();
        submitter.signal_stop();
        stop_accepted = true;
        stop_accepted_ns = steady_ns();
        while (staging.size() > 0 && Clock::now() < drain_deadline) {
          std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        emitted_after_stop = core.output_frames() - emitted_before;
        stale_after_stop = core.discarded_stale_frames() - stale_before;
      } else {
        while (staging.size() > 0 && Clock::now() < drain_deadline) {
          std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
      }
      if (staging.size() > 0) exit_reason = "drain_timeout";
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }

  g_abort.store(true);  // release the producer if it is parked on stdin
  submitter.signal_stop();
  producer.join();

  const double seconds = std::chrono::duration<double>(Clock::now() - t_start).count();
  sink.stop();  // clean deactivation instead of pulling zero-fill until close
  sink.close();
  flush_ledger();
  ledger_out.close();
  frontier_out.flush();
  frontier_out.close();

  std::ostringstream js;
  js << "{\"scenario\":\"" << opts.scenario << "\",\"target_node\":\"" << opts.node
     << "\",\"rate_in\":" << opts.rate << ",\"channels_in\":" << opts.channels
     << ",\"seconds\":\"" << seconds << "\",\"exit\":\"" << exit_reason << "\""
     << ",\"chunks\":" << chunks << ",\"stale_chunks\":" << stale_chunks
     << ",\"generation_bumps\":" << generation_bumps
     << ",\"submitted_frames\":" << submitter.submitted_frames()
     << ",\"submitted_samples\":" << submitter.submitted_samples()
     << ",\"tail_frames_submitted\":" << tail_frames_submitted
     << ",\"submit_retries\":" << submit_retries
     << ",\"peak_staged_frames\":" << submitter.peak_staged_frames()
     << ",\"final_staged_frames\":" << submitter.staged_frames()
     << ",\"ring_dropped\":" << submitter.ring_dropped()
     << ",\"backpressure_events\":" << submitter.backpressure_events()
     << ",\"wait_timeouts\":" << submitter.wait_timeouts()
     << ",\"invalid_submits\":" << submitter.invalid_submits()
     << ",\"output_frames\":" << core.output_frames()
     << ",\"output_samples\":" << core.output_samples()
     << ",\"underrun_frames\":" << core.underrun_frames()
     << ",\"startup_zero_frames\":" << core.startup_zero_frames()
     << ",\"tail_zero_frames\":" << core.tail_zero_frames()
     << ",\"discarded_stale_frames\":" << core.discarded_stale_frames()
     << ",\"frontier_samples\":" << frontier.samples()
     << ",\"frontier_violations\":" << frontier.violations()
     << ",\"last_submitted_samples\":" << submitter.submitted_samples()
     << ",\"last_consumed_samples\":" << core.output_samples()
     << ",\"process_cycles\":" << sink.process_cycles()
     << ",\"streaming_at_end\":" << (sink.is_streaming() ? "true" : "false")
     << ",\"sink_lost_observed\":" << (sink_lost_recorded ? "true" : "false")
     << ",\"stop_accepted\":" << (stop_accepted ? "true" : "false")
     << ",\"stop_accepted_ns\":" << stop_accepted_ns
     << ",\"staged_at_stop\":" << staged_at_stop
     << ",\"emitted_after_stop\":" << emitted_after_stop
     << ",\"stale_discarded_after_stop\":" << stale_after_stop
     << ",\"physical_silence_claimed\":false"
     << ",\"ledger_overflow\":" << core.ledger_overflow() << "}";

  const std::string json = js.str();
  std::ofstream stats(opts.stats, std::ios::trunc);
  stats << json << "\n";
  stats.flush();
  std::printf("%s\n", json.c_str());
  return 0;
}
