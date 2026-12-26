// diis-playback-control-server (issue #75, P6-V6): minimal local control plane
// for the P6 StopReceipt and read-only status (ADR-013 high-priority control
// channel; ADR-008 UDS framing + hello handshake).
//
// The server is a PipeWire-free E3/demo session driver: it composes the real
// frozen P3 PlaybackController, P5 BackpressureSubmitter/PlaybackSinkCore and
// P6-V5 PlaybackDrainGate/PlaybackControl, seeds a configurable number of
// frames through the ledger, then serves framed JSON messages over a 0600 UDS:
//   hello                       -> {"protocol_version":"0.3","accepted":true,...}
//   {"type":"playback.status"}  -> {"type":"playback.status","status":{...}}
//   {"type":"playback.explicit_stop","reason":"non_voice_confirmation"}
//                               -> playback.stop_receipt (3-field StopReceipt)
//                               -> playback.stop_accepted event envelope
//   {"type":"playback.record_physical_silence","method":"external_loopback",
//    "observed_ns":"<decimal>"} -> playback.physical_silence fact + event
// Stop Accepted and physical silence are distinct records; physical silence is
// never synthesized here (the command only records an observed external fact).
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <unistd.h>

#include "frame_ring.h"
#include "handshake.h"
#include "json_lite.h"
#include "playback_control.h"
#include "playback_controller.h"
#include "playback_drain_gate.h"
#include "playback_driver.h"
#include "shared_ring.h"
#include "uds.h"

using diis::audio::BackpressureSubmitter;
using diis::audio::FrameRing;
using diis::audio::PlaybackControl;
using diis::audio::PlaybackControlEvent;
using diis::audio::PlaybackControlEventKind;
using diis::audio::PlaybackControlSnapshot;
using diis::audio::PlaybackController;
using diis::audio::PlaybackDrainGate;
using diis::audio::PlaybackPhysicalSilence;
using diis::audio::PlaybackSinkCore;
using diis::audio::PlaybackStopReceipt;
using diis::audio::SubmitResult;

namespace {

using Clock = std::chrono::steady_clock;

std::uint64_t steady_ns() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch())
          .count());
}

struct Options {
  std::string socket_path;
  std::string tx_id = "tx-demo-1";
  std::string session_id = "s1";
  std::uint64_t epoch = 0;
  std::string aec_health = "UNAVAILABLE";
  std::string near_end = "UNKNOWN";
  bool reference_gap = false;
  std::uint32_t reverse_generation = 0;
  std::string gate_reason;
  bool interrupt = false;
  std::string barge_in_state = "DISARMED";
  int simulate_frames = 20;
  int written_frames = 12;
  bool idle = false;
  bool cutoff = true;
};

bool parse_u64(const std::string& text, std::uint64_t& out) {
  if (text.empty() || text.size() > 20) return false;
  for (char c : text) {
    if (c < '0' || c > '9') return false;
  }
  try {
    out = std::stoull(text);
  } catch (...) {
    return false;
  }
  return true;
}

bool parse_args(int argc, char** argv, Options& opts) {
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto next = [&](std::string& dst) {
      if (i + 1 >= argc) return false;
      dst = argv[++i];
      return true;
    };
    if (arg == "--socket") {
      if (!next(opts.socket_path)) return false;
    } else if (arg == "--tx-id") {
      if (!next(opts.tx_id)) return false;
    } else if (arg == "--session-id") {
      if (!next(opts.session_id)) return false;
    } else if (arg == "--epoch") {
      std::string v;
      if (!next(v) || !parse_u64(v, opts.epoch)) return false;
    } else if (arg == "--aec-health") {
      if (!next(opts.aec_health)) return false;
    } else if (arg == "--near-end") {
      if (!next(opts.near_end)) return false;
    } else if (arg == "--reference-gap") {
      opts.reference_gap = true;
    } else if (arg == "--reverse-generation") {
      std::string v;
      std::uint64_t n = 0;
      if (!next(v) || !parse_u64(v, n)) return false;
      opts.reverse_generation = static_cast<std::uint32_t>(n);
    } else if (arg == "--gate-reason") {
      if (!next(opts.gate_reason)) return false;
      opts.interrupt = opts.gate_reason == "OK";
    } else if (arg == "--barge-in-state") {
      if (!next(opts.barge_in_state)) return false;
    } else if (arg == "--interrupt") {
      opts.interrupt = true;
    } else if (arg == "--simulate-frames") {
      std::string v;
      std::uint64_t n = 0;
      if (!next(v) || !parse_u64(v, n) || n > 200) return false;
      opts.simulate_frames = static_cast<int>(n);
    } else if (arg == "--written-frames") {
      std::string v;
      std::uint64_t n = 0;
      if (!next(v) || !parse_u64(v, n) || n > 200) return false;
      opts.written_frames = static_cast<int>(n);
    } else if (arg == "--no-playback") {
      opts.idle = true;
    } else if (arg == "--no-cutoff") {
      opts.cutoff = false;
    } else {
      std::fprintf(stderr, "unknown or incomplete arg: %s\n", arg.c_str());
      return false;
    }
  }
  if (opts.socket_path.empty() || opts.tx_id.empty() || opts.session_id.empty()) return false;
  return true;
}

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

std::string request_id_field(const diis::ipc::JsonObject& object, long long& request_id) {
  request_id = -1;
  const auto it = object.find("request_id");
  if (it == object.end()) return "";
  if (it->second.type != diis::ipc::JsonValue::Type::Number) return "";
  const double n = it->second.number;
  if (n < 0 || n > 9e15 || n != std::floor(n)) return "";
  request_id = static_cast<long long>(n);
  return ",\"request_id\":" + std::to_string(request_id);
}

std::string error_json(const std::string& request_id, const std::string& code,
                       const std::string& message) {
  return "{\"type\":\"playback.error\"" + request_id + ",\"code\":\"" + json_escape(code) +
         "\",\"message\":\"" + json_escape(message) + "\"}";
}

}  // namespace

int main(int argc, char** argv) {
  Options opts;
  if (!parse_args(argc, argv, opts)) {
    std::fprintf(stderr,
                 "usage: %s --socket <path> [--tx-id ID] [--session-id ID] [--epoch N]\n"
                 "       [--aec-health UNAVAILABLE|ADAPTING|CONVERGED|DEGRADED]\n"
                 "       [--near-end NEAR_END|ECHO_ONLY|SILENCE|UNKNOWN] [--reference-gap]\n"
                 "       [--reverse-generation N] [--gate-reason REASON] [--interrupt]\n"
                 "       [--barge-in-state DISARMED|ARMED|CANDIDATE|STOPPING|SILENT]\n"
                 "       [--simulate-frames N] [--written-frames N] [--no-playback] [--no-cutoff]\n",
                 argv[0]);
    return 2;
  }

  diis::audio::SharedRing shared = diis::audio::create_shared_ring(diis::audio::kPlaybackRingFrames);
  if (shared.region == nullptr) {
    std::fprintf(stderr, "failed to create playback staging\n");
    return 2;
  }
  FrameRing staging(shared.region, shared.capacity);
  PlaybackController controller(staging);
  std::atomic<std::uint64_t> generation{1};
  BackpressureSubmitter submitter(controller, staging, generation);
  PlaybackSinkCore core(staging, generation);
  PlaybackDrainGate gate(controller, core);
  PlaybackControl control(opts.tx_id, opts.session_id, opts.epoch);

  if (!control.set_aec_observation(opts.aec_health, opts.near_end, opts.reference_gap,
                                   opts.reverse_generation)) {
    std::fprintf(stderr, "invalid --aec-health/--near-end value\n");
    return 2;
  }
  if (!control.set_barge_in_state(opts.barge_in_state)) {
    std::fprintf(stderr, "invalid --barge-in-state value\n");
    return 2;
  }
  if (!opts.gate_reason.empty()) control.record_gate_decision(opts.interrupt, opts.gate_reason);
  if (opts.idle) control.set_playing(false);

  if (!opts.idle) {
    std::array<std::uint8_t, diis::audio::kFramePayloadBytes> pcm{};
    for (int i = 0; i < opts.simulate_frames; ++i) {
      pcm[0] = static_cast<std::uint8_t>(i & 0xff);
      if (submitter.submit_frame(pcm.data(), pcm.size(), std::chrono::milliseconds(50)) !=
          SubmitResult::Submitted) {
        break;
      }
    }
    const int writes = std::min(opts.written_frames, opts.simulate_frames);
    const std::uint64_t base = steady_ns();
    PlaybackSinkCore::ConsumedFrame out{};
    for (int i = 0; i < writes; ++i) {
      if (core.next_output_frame(out) != PlaybackSinkCore::Outcome::Emitted) break;
      core.mark_written(out, base + static_cast<std::uint64_t>(i) * 10'000'000ULL);
    }
  }

  diis::ipc::UnixControlServer server;
  std::string error;
  if (!server.listen(opts.socket_path, error)) {
    std::fprintf(stderr, "listen failed: %s\n", error.c_str());
    return 1;
  }
  std::printf("LISTENING %s tx=%s\n", opts.socket_path.c_str(), opts.tx_id.c_str());
  std::fflush(stdout);

  std::uint64_t event_seq = 0;
  for (;;) {
    uid_t uid = 0;
    gid_t gid = 0;
    const int fd = server.accept_peer(uid, gid, error);
    if (fd < 0) {
      std::fprintf(stderr, "accept failed: %s\n", error.c_str());
      continue;
    }
    std::string hello;
    if (!diis::ipc::recv_frame(fd, hello)) {
      ::close(fd);
      continue;
    }
    const auto ack = diis::ipc::negotiate_hello(hello);
    if (!diis::ipc::send_frame(fd, diis::ipc::hello_ack_to_json(ack)) || !ack.accepted) {
      ::close(fd);
      continue;
    }
    std::string raw;
    while (diis::ipc::recv_frame(fd, raw)) {
      diis::ipc::JsonObject object;
      std::string parse_error;
      long long request_id = -1;
      std::string rid_field;
      if (!diis::ipc::parse_object(raw, object, parse_error)) {
        diis::ipc::send_frame(fd, error_json("", "INVALID_ARGUMENT",
                                             "malformed JSON object: " + parse_error));
        continue;
      }
      rid_field = request_id_field(object, request_id);
      const auto type_it = object.find("type");
      if (type_it == object.end() ||
          type_it->second.type != diis::ipc::JsonValue::Type::String) {
        diis::ipc::send_frame(fd, error_json(rid_field, "INVALID_ARGUMENT", "type required"));
        continue;
      }
      const std::string& type = type_it->second.text;

      auto send_events = [&](const std::vector<PlaybackControlEvent>& events,
                             const PlaybackControlSnapshot& snap) {
        for (const auto& ev : events) {
          ++event_seq;
          diis::ipc::send_frame(fd, event_envelope_json(ev, event_seq, snap));
        }
      };

      if (type == "playback.status") {
        const auto snap = control.snapshot();
        diis::ipc::send_frame(
            fd, "{\"type\":\"playback.status\"" + rid_field + ",\"status\":" +
                    status_json(snap) + "}");
      } else if (type == "playback.explicit_stop") {
        std::string reason = "non_voice_confirmation";
        const auto reason_it = object.find("reason");
        if (reason_it != object.end() &&
            reason_it->second.type == diis::ipc::JsonValue::Type::String &&
            !reason_it->second.text.empty()) {
          reason = reason_it->second.text;
        }
        const auto receipt = control.accept_stop(controller, core, steady_ns(), reason);
        if (opts.cutoff && gate.trigger(receipt.accepted_ns)) {
          // Model one device process cycle (1024-sample quantum at 48 kHz) so
          // the cutoff/ledger counters referenced by physical silence are
          // populated. This is not a physical-silence claim.
          const std::uint64_t drain_done_ns = receipt.accepted_ns + 21'333'333ULL;
          gate.drain_cycle(nullptr, gate.quantum_bytes(), drain_done_ns);
        }
        const auto events = control.drain_events();
        const auto snap = control.snapshot();
        diis::ipc::send_frame(fd, "{\"type\":\"playback.stop_receipt\"" + rid_field +
                                      ",\"receipt\":" + receipt_json(receipt) +
                                      ",\"source\":\"" + json_escape(reason) + "\"}");
        send_events(events, snap);
      } else if (type == "playback.record_physical_silence") {
        const auto method_it = object.find("method");
        const auto observed_it = object.find("observed_ns");
        std::string method;
        std::uint64_t observed_ns = 0;
        bool ok = method_it != object.end() &&
                  method_it->second.type == diis::ipc::JsonValue::Type::String &&
                  observed_it != object.end();
        if (ok) {
          method = method_it->second.text;
          if (observed_it->second.type == diis::ipc::JsonValue::Type::String) {
            ok = parse_u64(observed_it->second.text, observed_ns);
          } else if (observed_it->second.type == diis::ipc::JsonValue::Type::Number) {
            const double n = observed_it->second.number;
            ok = n >= 0 && n <= 9e15 && n == std::floor(n);
            if (ok) observed_ns = static_cast<std::uint64_t>(n);
          } else {
            ok = false;
          }
        }
        if (!ok) {
          diis::ipc::send_frame(fd, error_json(rid_field, "INVALID_ARGUMENT",
                                               "method and decimal observed_ns required"));
          continue;
        }
        if (!control.record_physical_silence(observed_ns, method, gate, core,
                                             submitter.submitted_frames())) {
          diis::ipc::send_frame(fd, error_json(
                                        rid_field, "INVALID_ARGUMENT",
                                        "physical silence rejected (stop not accepted, "
                                        "already recorded, invalid method, or observed_ns < "
                                        "accepted_ns)"));
          continue;
        }
        const auto events = control.drain_events();
        const auto snap = control.snapshot();
        diis::ipc::send_frame(fd, "{\"type\":\"playback.physical_silence\"" + rid_field +
                                      ",\"physical_silence\":" +
                                      physical_silence_json(*snap.physical_silence) + "}");
        send_events(events, snap);
      } else {
        diis::ipc::send_frame(fd, error_json(rid_field, "UNSUPPORTED",
                                             "unknown control message type: " + type));
      }
    }
    ::close(fd);
  }
  return 0;
}
