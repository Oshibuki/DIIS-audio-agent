// P4 native ASR harness (drives diis-asr-service over UDS + SCM_RIGHTS memfd).
//
// Used by V7 (#48) target-machine self-tests and by scripts/acceptance/asr_e4_run.sh
// (V9 #51). Produces one JSONL event stream compatible with asr_metrics.py plus a
// flat `CLIP_JSON {...}` line per utterance with partial/final counts and the
// position of the first non-empty partial relative to speech end.
//
// Audio never enters JSON control messages; only PCM frames in the memfd ring.

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "fd_pass.h"
#include "frame_ring.h"
#include "json_lite.h"
#include "shared_ring.h"
#include "uds.h"

namespace {

using Clock = std::chrono::steady_clock;
using diis::ipc::JsonObject;
using diis::ipc::JsonValue;

struct Options {
  std::string socket_path;
  std::string manifest;
  std::string wav;
  std::string utterance_id = "u1";
  std::string wav_root;
  std::string cv_audio_dir;
  std::string events_path;
  std::string pace = "offline";  // "offline" or "realtime"
  int tail_silence_ms = 0;
  int preroll_ms = 0;
  int wait_endpoint_ms = 0;   // >0: endpoint-only, do not call asr.finalize
  int finalize_after_ms = 0;  // sleep before sending asr.finalize (race window)
  int settle_ms = 300;        // keep draining after first terminal for late dupes
  int timeout_ms = 8000;
  std::uint64_t ring_capacity = 1024;
};

void usage(const char* argv0) {
  std::fprintf(stderr,
               "usage: %s --socket PATH (--manifest FILE | --wav FILE) [options]\n"
               "  [--wav-root DIR] [--cv-audio-dir DIR] [--events FILE] [--utterance-id ID]\n"
               "  [--pace realtime|offline] [--tail-silence-ms N] [--preroll-ms N]\n"
               "  [--wait-endpoint-ms N] [--finalize-after-ms N] [--settle-ms N]\n"
               "  [--timeout-ms N] [--ring-capacity N]\n",
               argv0);
}

bool parse_args(int argc, char** argv, Options& o) {
  for (int i = 1; i < argc; ++i) {
    const std::string k = argv[i];
    auto next = [&](std::string* out) -> bool {
      if (i + 1 >= argc) return false;
      *out = argv[++i];
      return true;
    };
    std::string v;
    if (k == "--socket") {
      if (!next(&o.socket_path)) return false;
    } else if (k == "--manifest") {
      if (!next(&o.manifest)) return false;
    } else if (k == "--wav") {
      if (!next(&o.wav)) return false;
    } else if (k == "--utterance-id") {
      if (!next(&o.utterance_id)) return false;
    } else if (k == "--wav-root") {
      if (!next(&o.wav_root)) return false;
    } else if (k == "--cv-audio-dir") {
      if (!next(&o.cv_audio_dir)) return false;
    } else if (k == "--events") {
      if (!next(&o.events_path)) return false;
    } else if (k == "--pace") {
      if (!next(&o.pace)) return false;
      if (o.pace != "realtime" && o.pace != "offline") return false;
    } else if (k == "--tail-silence-ms") {
      if (!next(&v)) return false;
      o.tail_silence_ms = std::stoi(v);
    } else if (k == "--preroll-ms") {
      if (!next(&v)) return false;
      o.preroll_ms = std::stoi(v);
    } else if (k == "--wait-endpoint-ms") {
      if (!next(&v)) return false;
      o.wait_endpoint_ms = std::stoi(v);
    } else if (k == "--finalize-after-ms") {
      if (!next(&v)) return false;
      o.finalize_after_ms = std::stoi(v);
    } else if (k == "--settle-ms") {
      if (!next(&v)) return false;
      o.settle_ms = std::stoi(v);
    } else if (k == "--timeout-ms") {
      if (!next(&v)) return false;
      o.timeout_ms = std::stoi(v);
    } else if (k == "--ring-capacity") {
      if (!next(&v)) return false;
      o.ring_capacity = static_cast<std::uint64_t>(std::stoull(v));
    } else if (k == "--help" || k == "-h") {
      usage(argv[0]);
      return false;
    } else {
      std::fprintf(stderr, "unknown argument: %s\n", k.c_str());
      return false;
    }
  }
  if (o.socket_path.empty() || (o.manifest.empty() == o.wav.empty()) ||
      o.ring_capacity < 8 || (o.ring_capacity & (o.ring_capacity - 1)) != 0) {
    usage(argv[0]);
    return false;
  }
  return true;
}

long long now_ms(Clock::time_point t0) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
}

std::string field_string(const JsonObject& o, const char* key) {
  const auto it = o.find(key);
  return it != o.end() && it->second.type == JsonValue::Type::String ? it->second.text : "";
}

double field_num(const JsonObject& o, const char* key) {
  const auto it = o.find(key);
  return it != o.end() && it->second.type == JsonValue::Type::Number ? it->second.number : 0.0;
}

bool load_wav(const std::string& path, std::vector<std::int16_t>& pcm, std::string& err) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    err = "cannot open WAV: " + path;
    return false;
  }
  const std::vector<std::uint8_t> b((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
  if (b.size() < 44 || std::memcmp(b.data(), "RIFF", 4) != 0 ||
      std::memcmp(b.data() + 8, "WAVE", 4) != 0) {
    err = "not RIFF/WAVE: " + path;
    return false;
  }
  auto le16 = [&](std::size_t p) -> std::uint16_t {
    return static_cast<std::uint16_t>(b[p] | (static_cast<std::uint16_t>(b[p + 1]) << 8));
  };
  auto le32 = [&](std::size_t p) -> std::uint32_t {
    return static_cast<std::uint32_t>(b[p]) | (static_cast<std::uint32_t>(b[p + 1]) << 8) |
           (static_cast<std::uint32_t>(b[p + 2]) << 16) |
           (static_cast<std::uint32_t>(b[p + 3]) << 24);
  };
  std::uint16_t format = 0, channels = 0, bits = 0;
  std::uint32_t rate = 0;
  std::size_t data_off = 0, data_len = 0;
  for (std::size_t pos = 12; pos + 8 <= b.size();) {
    const std::string id(reinterpret_cast<const char*>(b.data() + pos), 4);
    const std::uint32_t len = le32(pos + 4);
    const std::size_t body = pos + 8;
    if (body + len > b.size()) break;
    if (id == "fmt ") {
      format = le16(body);
      channels = le16(body + 2);
      rate = le32(body + 4);
      bits = le16(body + 14);
    } else if (id == "data") {
      data_off = body;
      data_len = len;
      break;
    }
    pos = body + len + (len & 1);
  }
  if (format != 1 || channels != 1 || bits != 16 || rate != 16000 || data_len == 0) {
    err = "expected 16 kHz mono s16le WAV: " + path;
    return false;
  }
  pcm.resize(data_len / 2);
  for (std::size_t i = 0; i < pcm.size(); ++i) {
    pcm[i] = static_cast<std::int16_t>(le16(data_off + i * 2));
  }
  return true;
}

// Extracts each flat JSON object inside the manifest's top-level "items" array
// and delegates parsing to the shared json_lite parser (items are flat objects).
bool parse_manifest_items(const std::string& text, std::vector<JsonObject>& items, std::string& err) {
  const auto key = text.find("\"items\"");
  if (key == std::string::npos) {
    err = "manifest missing items";
    return false;
  }
  const auto open_br = text.find('[', key);
  if (open_br == std::string::npos) {
    err = "manifest items is not an array";
    return false;
  }
  std::size_t pos = open_br + 1;
  while (pos < text.size()) {
    const auto c = text[pos];
    if (c == ']') return true;
    if (c == '{') {
      const std::size_t start = pos;
      int depth = 0;
      bool in_str = false;
      for (; pos < text.size(); ++pos) {
        const char ch = text[pos];
        if (in_str) {
          if (ch == '\\') {
            ++pos;
          } else if (ch == '"') {
            in_str = false;
          }
          continue;
        }
        if (ch == '"') in_str = true;
        else if (ch == '{') ++depth;
        else if (ch == '}') {
          --depth;
          if (depth == 0) {
            ++pos;
            break;
          }
        }
      }
      JsonObject item;
      if (!diis::ipc::parse_object(text.substr(start, pos - start), item, err)) {
        err = "manifest item parse failed: " + err;
        return false;
      }
      items.push_back(std::move(item));
      continue;
    }
    ++pos;
  }
  err = "manifest items array unterminated";
  return false;
}

std::string resolve_audio_path(const std::string& ref, const std::string& wav_root,
                               const std::string& cv_dir, const std::string& manifest) {
  if (ref.rfind("cv:", 0) == 0 && !cv_dir.empty()) {
    return cv_dir + "/" + ref.substr(3);
  }
  if (!ref.empty() && ref.front() == '/') return ref;
  std::string base = wav_root;
  if (base.empty()) {
    const auto slash = manifest.find_last_of('/');
    base = slash == std::string::npos ? "." : manifest.substr(0, slash);
  }
  return base + "/" + ref;
}

int connect_control(const std::string& socket_path) {
  const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  if (socket_path.size() >= sizeof(addr.sun_path)) {
    ::close(fd);
    return -1;
  }
  std::strncpy(addr.sun_path, socket_path.c_str(), sizeof(addr.sun_path) - 1);
  if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    ::close(fd);
    return -1;
  }
  return fd;
}

JsonObject base_req(const char* type, int req_id) {
  JsonObject o;
  o["type"] = JsonValue::make_string(type);
  o["request_id"] = JsonValue::make_number(req_id);
  return o;
}

struct Client {
  int fd = -1;
  int next_req = 1;
  std::uint64_t epoch = 1;
  Clock::time_point t0 = Clock::now();
  FILE* events = nullptr;

  long long partials = 0;
  long long finals = 0;
  long long errors = 0;
  long long first_partial_t_ms = -1;
  std::string final_text;
  std::string error_code;

  long long terminal_count() const { return finals + errors; }

  void record_event(const JsonObject& m) {
    const std::string type = field_string(m, "type");
    const std::string uid = field_string(m, "utterance_id");
    std::string text = field_string(m, "text");
    if (type == "asr.partial") {
      ++partials;
      if (!text.empty() && first_partial_t_ms < 0) first_partial_t_ms = now_ms(t0);
    } else if (type == "asr.final") {
      ++finals;
      final_text = text;
    } else if (type == "asr.error") {
      ++errors;
      text = field_string(m, "error_message");
      error_code = field_string(m, "error_code");
    }

    const long long t = now_ms(t0);
    JsonObject out;
    out["type"] = JsonValue::make_string(type);
    out["utterance_id"] = JsonValue::make_string(uid);
    out["text"] = JsonValue::make_string(text);
    out["t_ms"] = JsonValue::make_number(static_cast<double>(t));
    out["revision"] = JsonValue::make_number(field_num(m, "revision"));
    out["start_sample"] = JsonValue::make_number(field_num(m, "start_sample"));
    out["end_sample"] = JsonValue::make_number(field_num(m, "end_sample"));
    out["epoch"] = JsonValue::make_number(field_num(m, "epoch"));
    const std::string line = diis::ipc::dump_object(out) + "\n";
    if (events) {
      std::fwrite(line.data(), 1, line.size(), events);
      std::fflush(events);
    }
    std::printf("EVENT %s uid=%s t_ms=%lld text=%s\n", type.c_str(), uid.c_str(), t, text.c_str());
    std::fflush(stdout);
  }

  int poll_message(JsonObject& msg, int timeout_ms) {
    pollfd pfd{fd, POLLIN, 0};
    const int r = ::poll(&pfd, 1, timeout_ms);
    if (r <= 0) return r;
    if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) return -1;
    std::string payload;
    if (!diis::ipc::recv_frame(fd, payload)) return -1;
    std::string err;
    if (!diis::ipc::parse_object(payload, msg, err)) return -1;
    const std::string t = field_string(msg, "type");
    if (t == "asr.partial" || t == "asr.final" || t == "asr.error") {
      record_event(msg);
    }
    return 1;
  }

  bool send_req(const JsonObject& body) {
    return diis::ipc::send_frame(fd, diis::ipc::dump_object(body));
  }

  bool await_response(int req_id, JsonObject& resp, int timeout_ms = 10000) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    for (;;) {
      const auto remain =
          std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
      if (remain <= 0) return false;
      JsonObject m;
      const int r = poll_message(m, static_cast<int>(std::min<long long>(remain, 1000)));
      if (r < 0) return false;
      if (r == 0) continue;
      const auto id_it = m.find("request_id");
      if (id_it != m.end() && id_it->second.type == JsonValue::Type::Number &&
          static_cast<int>(id_it->second.number) == req_id) {
        resp = std::move(m);
        return field_string(resp, "type") != "asr.rejected";
      }
    }
  }

  bool request(const JsonObject& body, JsonObject& resp, int timeout_ms = 10000) {
    const int req_id = static_cast<int>(body.at("request_id").number);
    if (!send_req(body)) return false;
    return await_response(req_id, resp, timeout_ms);
  }
};

void sleep_and_drain(Client& c, int duration_ms) {
  if (duration_ms <= 0) return;
  const auto deadline = Clock::now() + std::chrono::milliseconds(duration_ms);
  while (true) {
    const auto remain =
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
    if (remain <= 0) break;
    JsonObject m;
    if (c.poll_message(m, static_cast<int>(std::min<long long>(remain, 20))) < 0) break;
  }
}

bool push_one_frame(Client& c, diis::audio::FrameRing& frames, const std::int16_t* pcm,
                    std::uint64_t seq, bool discontinuity) {
  diis::audio::FrameHeader h{};
  h.generation = 1;
  h.sequence = seq;
  h.start_sample = seq * 160;
  h.end_sample = (seq + 1) * 160;
  h.monotonic_timestamp_ns = static_cast<std::uint64_t>(now_ms(c.t0)) * 1000000ULL;
  h.sample_rate = 16000;
  h.channels = 1;
  h.format = diis::audio::AudioFormat::S16LE;
  h.discontinuity = discontinuity;
  if (!frames.push(h, pcm, 160 * sizeof(std::int16_t))) return false;

  JsonObject req = base_req("asr.push", c.next_req++);
  req["sequence"] = JsonValue::make_number(static_cast<double>(seq));
  req["start_sample"] = JsonValue::make_number(static_cast<double>(h.start_sample));
  req["end_sample"] = JsonValue::make_number(static_cast<double>(h.end_sample));
  req["monotonic_timestamp_ns"] =
      JsonValue::make_number(static_cast<double>(h.monotonic_timestamp_ns));
  req["generation"] = JsonValue::make_number(1);
  req["epoch"] = JsonValue::make_number(static_cast<double>(c.epoch));
  req["discontinuity"] = JsonValue::make_bool(discontinuity);
  req["backpressure"] = JsonValue::make_bool(false);
  req["byte_length"] = JsonValue::make_number(320);
  JsonObject resp;
  return c.request(req, resp) && field_string(resp, "type") == "asr.accepted";
}

struct ClipItem {
  std::string id;
  std::string audio_ref;
};

bool run_clip(const Options& o, const ClipItem& item, const std::string& wav_path,
              std::uint64_t epoch, FILE* events_fp) {
  std::vector<std::int16_t> pcm;
  std::string err;
  if (!load_wav(wav_path, pcm, err)) {
    JsonObject j;
    j["id"] = JsonValue::make_string(item.id);
    j["blocked"] = JsonValue::make_bool(true);
    j["reason"] = JsonValue::make_string(err);
    std::printf("CLIP_JSON %s\n", diis::ipc::dump_object(j).c_str());
    std::fflush(stdout);
    return false;
  }

  Client c;
  c.events = events_fp;
  c.fd = connect_control(o.socket_path);
  c.t0 = Clock::now();
  c.epoch = epoch;
  if (c.fd < 0) {
    std::fprintf(stderr, "harness: connect failed\n");
    return false;
  }

  JsonObject hello;
  hello["protocol_version"] = JsonValue::make_string("0.3");
  hello["schema_revision"] = JsonValue::make_number(1);
  hello["role"] = JsonValue::make_string("voice-runtime");
  std::string ack_text, parse_err;
  JsonObject ack;
  bool ok = diis::ipc::send_frame(c.fd, diis::ipc::dump_object(hello)) &&
            diis::ipc::recv_frame(c.fd, ack_text) &&
            diis::ipc::parse_object(ack_text, ack, parse_err);
  const auto acc_it = ack.find("accepted");
  if (!ok || acc_it == ack.end() || acc_it->second.type != JsonValue::Type::Bool ||
      !acc_it->second.boolean) {
    std::fprintf(stderr, "harness: handshake rejected\n");
    ::close(c.fd);
    return false;
  }

  JsonObject open = base_req("asr.open", c.next_req++);
  open["session_id"] = JsonValue::make_string("sess-" + item.id);
  open["epoch"] = JsonValue::make_number(static_cast<double>(epoch));
  open["language"] = JsonValue::make_string("zh-CN");
  JsonObject resp;
  if (!c.request(open, resp) || field_string(resp, "type") != "asr.opened") {
    std::fprintf(stderr, "harness: asr.open rejected\n");
    ::close(c.fd);
    return false;
  }

  diis::audio::SharedRing ring = diis::audio::create_shared_ring(o.ring_capacity);
  if (ring.region == nullptr) {
    ::close(c.fd);
    return false;
  }
  const int ring_req_id = c.next_req++;
  JsonObject ring_req = base_req("asr.ring", ring_req_id);
  ring_req["has_fd"] = JsonValue::make_bool(true);
  ring_req["capacity"] = JsonValue::make_number(static_cast<double>(ring.capacity));
  ring_req["ring_bytes"] = JsonValue::make_number(static_cast<double>(ring.bytes));
  ring_req["source_id"] = JsonValue::make_string("harness-mic");
  ring_req["generation"] = JsonValue::make_number(1);
  ring_req["sample_rate"] = JsonValue::make_number(16000);
  ring_req["channels"] = JsonValue::make_number(1);
  if (!c.send_req(ring_req) || !diis::ipc::send_fd(c.fd, ring.fd) ||
      !c.await_response(ring_req_id, resp) || field_string(resp, "type") != "asr.ring_ok") {
    std::fprintf(stderr, "harness: asr.ring rejected\n");
    ::close(c.fd);
    return false;
  }
  diis::audio::FrameRing frames(ring.region, ring.capacity);

  const std::size_t speech_frames = (pcm.size() + 159) / 160;
  const std::size_t preroll_frames =
      std::min(speech_frames, static_cast<std::size_t>(std::max(0, o.preroll_ms) / 10));
  std::vector<std::int16_t> zeros(160, 0);

  auto sample_at = [&](std::size_t idx) -> std::int16_t {
    return idx < pcm.size() ? pcm[idx] : 0;
  };
  auto frame_ptr = [&](std::size_t fidx, std::vector<std::int16_t>& buf) -> const std::int16_t* {
    if (fidx >= speech_frames) return zeros.data();
    buf.resize(160);
    for (std::size_t i = 0; i < 160; ++i) buf[i] = sample_at(fidx * 160 + i);
    return buf.data();
  };
  std::vector<std::int16_t> frame_buf(160);

  if (preroll_frames > 0) {
    for (std::size_t i = 0; i < preroll_frames; ++i) {
      diis::audio::FrameHeader h{};
      h.generation = 1;
      h.sequence = i;
      h.start_sample = i * 160;
      h.end_sample = (i + 1) * 160;
      h.monotonic_timestamp_ns = static_cast<std::uint64_t>(now_ms(c.t0)) * 1000000ULL;
      h.sample_rate = 16000;
      h.channels = 1;
      h.format = diis::audio::AudioFormat::S16LE;
      if (!frames.push(h, frame_ptr(i, frame_buf), 320)) {
        ::close(c.fd);
        return false;
      }
    }
    JsonObject prime = base_req("asr.prime", c.next_req++);
    prime["frames"] = JsonValue::make_number(static_cast<double>(preroll_frames));
    prime["start_sample"] = JsonValue::make_number(0);
    prime["end_sample"] = JsonValue::make_number(static_cast<double>(preroll_frames * 160));
    if (!c.request(prime, resp) || field_string(resp, "type") != "asr.primed") {
      std::fprintf(stderr, "harness: asr.prime rejected\n");
      ::close(c.fd);
      return false;
    }
  }

  JsonObject claim = base_req("asr.claim", c.next_req++);
  claim["utterance_id"] = JsonValue::make_string(item.id);
  if (!c.request(claim, resp) || field_string(resp, "type") != "asr.claimed") {
    std::fprintf(stderr, "harness: asr.claim rejected\n");
    ::close(c.fd);
    return false;
  }

  const std::size_t tail_frames = static_cast<std::size_t>(std::max(0, o.tail_silence_ms) / 10);
  const std::size_t total_frames = speech_frames + tail_frames;
  const auto push_start = Clock::now();
  long long audio_end_ms = -1;

  bool stopped_on_endpoint = false;
  for (std::size_t seq = preroll_frames; seq < total_frames; ++seq) {
    if (c.terminal_count() >= 1) {
      stopped_on_endpoint = true;
      audio_end_ms = now_ms(c.t0);
      break;
    }
    if (o.pace == "realtime") {
      const auto target = push_start + std::chrono::milliseconds((seq - preroll_frames) * 10);
      if (target > Clock::now()) std::this_thread::sleep_until(target);
    }
    if (!push_one_frame(c, frames, frame_ptr(seq, frame_buf), seq, false)) {
      std::fprintf(stderr, "harness: asr.push failed at seq=%zu\n", seq);
      ::close(c.fd);
      return false;
    }
    if (seq + 1 == speech_frames) audio_end_ms = now_ms(c.t0);
  }
  if (audio_end_ms < 0 || stopped_on_endpoint) audio_end_ms = now_ms(c.t0);

  bool endpoint_timeout = false;
  if (o.wait_endpoint_ms > 0) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(o.wait_endpoint_ms);
    while (c.terminal_count() < 1 && Clock::now() < deadline) {
      JsonObject m;
      const auto remain = std::chrono::duration_cast<std::chrono::milliseconds>(
                              deadline - Clock::now()).count();
      if (c.poll_message(m, static_cast<int>(std::max<long long>(1, remain))) < 0) break;
    }
    endpoint_timeout = c.terminal_count() == 0;
  } else {
    sleep_and_drain(c, o.finalize_after_ms);
    JsonObject fin = base_req("asr.finalize", c.next_req++);
    fin["utterance_id"] = JsonValue::make_string(item.id);
    fin["timeout_ms"] = JsonValue::make_number(3000);
    const bool ack_ok = c.request(fin, resp, o.timeout_ms);
    if (!ack_ok) std::fprintf(stderr, "harness: asr.finalize rejected/timed out\n");
    const auto deadline = Clock::now() + std::chrono::milliseconds(o.timeout_ms);
    while (c.terminal_count() < 1 && Clock::now() < deadline) {
      JsonObject m;
      const auto remain = std::chrono::duration_cast<std::chrono::milliseconds>(
                              deadline - Clock::now()).count();
      if (c.poll_message(m, static_cast<int>(std::max<long long>(1, remain))) < 0) break;
    }
  }

  sleep_and_drain(c, o.settle_ms);

  long long svc_partial = -1, svc_final = -1, svc_error = -1, svc_timeout = -1;
  JsonObject stats_req = base_req("asr.stats", c.next_req++);
  if (c.request(stats_req, resp)) {
    svc_partial = static_cast<long long>(field_num(resp, "partial_count"));
    svc_final = static_cast<long long>(field_num(resp, "final_count"));
    svc_error = static_cast<long long>(field_num(resp, "error_count"));
    svc_timeout = static_cast<long long>(field_num(resp, "finalize_timeout_count"));
  }

  JsonObject close_req = base_req("asr.close", c.next_req++);
  c.request(close_req, resp, 2000);
  ::close(c.fd);

  JsonObject j;
  j["id"] = JsonValue::make_string(item.id);
  j["blocked"] = JsonValue::make_bool(false);
  j["epoch"] = JsonValue::make_number(static_cast<double>(epoch));
  j["audio_ms"] = JsonValue::make_number(static_cast<double>(pcm.size() / 16));
  j["partial_events"] = JsonValue::make_number(static_cast<double>(c.partials));
  j["final_events"] = JsonValue::make_number(static_cast<double>(c.finals));
  j["error_events"] = JsonValue::make_number(static_cast<double>(c.errors));
  j["first_partial_t_ms"] = JsonValue::make_number(static_cast<double>(c.first_partial_t_ms));
  j["audio_end_t_ms"] = JsonValue::make_number(static_cast<double>(audio_end_ms));
  j["first_partial_rel_ms"] = JsonValue::make_number(
      static_cast<double>(c.first_partial_t_ms >= 0 ? c.first_partial_t_ms - audio_end_ms : -1));
  j["first_partial_before_audio_end"] =
      JsonValue::make_bool(c.first_partial_t_ms >= 0 && c.first_partial_t_ms < audio_end_ms);
  j["final_text"] = JsonValue::make_string(c.final_text);
  j["error_code"] = JsonValue::make_string(c.error_code);
  j["endpoint_timeout"] = JsonValue::make_bool(endpoint_timeout);
  j["stopped_on_endpoint"] = JsonValue::make_bool(stopped_on_endpoint);
  j["service_partial_count"] = JsonValue::make_number(static_cast<double>(svc_partial));
  j["service_final_count"] = JsonValue::make_number(static_cast<double>(svc_final));
  j["service_error_count"] = JsonValue::make_number(static_cast<double>(svc_error));
  j["service_finalize_timeout_count"] = JsonValue::make_number(static_cast<double>(svc_timeout));
  std::printf("CLIP_JSON %s\n", diis::ipc::dump_object(j).c_str());
  std::fflush(stdout);
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  Options opt;
  if (!parse_args(argc, argv, opt)) return 2;

  FILE* events_fp = nullptr;
  if (!opt.events_path.empty()) {
    events_fp = std::fopen(opt.events_path.c_str(), "w");
    if (!events_fp) {
      std::fprintf(stderr, "cannot open events file: %s\n", opt.events_path.c_str());
      return 2;
    }
  }

  std::vector<ClipItem> clips;
  std::size_t manifest_blocked = 0;
  if (!opt.manifest.empty()) {
    std::ifstream in(opt.manifest);
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    std::vector<JsonObject> items;
    std::string err;
    if (!in || !parse_manifest_items(text, items, err)) {
      std::fprintf(stderr, "manifest parse failed: %s\n", err.c_str());
      if (events_fp) std::fclose(events_fp);
      return 2;
    }
    for (const auto& item : items) {
      if (field_string(item, "status") == "blocked") {
        ++manifest_blocked;
        continue;
      }
      ClipItem c;
      c.id = field_string(item, "id");
      c.audio_ref = resolve_audio_path(field_string(item, "audio_ref"), opt.wav_root,
                                       opt.cv_audio_dir, opt.manifest);
      clips.push_back(std::move(c));
    }
  } else {
    clips.push_back({opt.utterance_id, opt.wav});
  }

  std::size_t ok_count = 0, blocked_count = manifest_blocked;
  for (std::size_t i = 0; i < clips.size(); ++i) {
    if (run_clip(opt, clips[i], clips[i].audio_ref, i + 1, events_fp)) {
      ++ok_count;
    } else {
      ++blocked_count;
    }
  }
  if (events_fp) std::fclose(events_fp);
  std::printf("HARNESS_SUMMARY clips=%zu ok=%zu blocked=%zu\n", clips.size(), ok_count, blocked_count);
  std::fflush(stdout);
  return ok_count == clips.size() ? 0 : 1;
}
