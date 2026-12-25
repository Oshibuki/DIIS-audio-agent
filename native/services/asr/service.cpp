#include "service.h"

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "fake_engine.h"
#include "fd_pass.h"
#include "frame_ring.h"
#include "handshake.h"
#include "json_lite.h"
#include "ring_layout.h"
#include "session.h"
#include "shared_ring.h"
#include "uds.h"

namespace diis::asr {
namespace {

using diis::ipc::JsonObject;
using diis::ipc::JsonValue;

bool get_string(const JsonObject& object, const char* key, std::string& out, bool required = true) {
  const auto it = object.find(key);
  if (it == object.end() || it->second.type != JsonValue::Type::String) return !required;
  out = it->second.text;
  return true;
}

bool get_u64(const JsonObject& object, const char* key, std::uint64_t& out, bool required = true,
             std::uint64_t fallback = 0) {
  const auto it = object.find(key);
  if (it == object.end() || it->second.type != JsonValue::Type::Number) {
    out = fallback;
    return !required;
  }
  if (!std::isfinite(it->second.number) || it->second.number < 0 ||
      it->second.number != std::floor(it->second.number)) {
    return false;
  }
  out = static_cast<std::uint64_t>(it->second.number);
  return true;
}

bool get_int(const JsonObject& object, const char* key, int& out, bool required = true, int fallback = 0) {
  std::uint64_t value = 0;
  if (!get_u64(object, key, value, required, static_cast<std::uint64_t>(fallback))) return false;
  if (value > 1000000) return false;
  out = static_cast<int>(value);
  return true;
}

bool get_bool(const JsonObject& object, const char* key, bool& out, bool fallback = false) {
  const auto it = object.find(key);
  if (it == object.end() || it->second.type != JsonValue::Type::Bool) {
    out = fallback;
    return true;
  }
  out = it->second.boolean;
  return true;
}

bool request_id_of(const JsonObject& object, JsonObject& out) {
  const auto it = object.find("request_id");
  if (it == object.end()) return false;
  out["request_id"] = it->second;
  return true;
}

void respond(int fd, const char* type, const JsonObject& request, JsonObject body) {
  body["type"] = JsonValue::make_string(type);
  request_id_of(request, body);
  diis::ipc::send_frame(fd, diis::ipc::dump_object(body));
}

void reject(int fd, const JsonObject& request, const std::string& code, const std::string& message) {
  JsonObject body;
  body["code"] = JsonValue::make_string(code);
  body["message"] = JsonValue::make_string(message);
  respond(fd, "asr.rejected", request, std::move(body));
}

void send_events(int fd, const std::vector<SessionEvent>& events) {
  for (const auto& event : events) {
    JsonObject body;
    if (event.kind == SessionEvent::Kind::Error) {
      body["type"] = JsonValue::make_string("asr.error");
      body["error_code"] = JsonValue::make_string(event.error_code);
      body["error_message"] = JsonValue::make_string(event.error_message);
      body["retryable"] = JsonValue::make_bool(event.retryable);
      body["utterance_id"] = JsonValue::make_string(event.utterance_id);
      body["epoch"] = JsonValue::make_number(static_cast<double>(event.epoch));
    } else {
      body["type"] = JsonValue::make_string(event.kind == SessionEvent::Kind::Final ? "asr.final"
                                                                                    : "asr.partial");
      body["utterance_id"] = JsonValue::make_string(event.utterance_id);
      body["revision"] = JsonValue::make_number(static_cast<double>(event.revision));
      body["text"] = JsonValue::make_string(event.text);
      body["source_id"] = JsonValue::make_string(event.source_id);
      body["generation"] = JsonValue::make_number(static_cast<double>(event.generation));
      body["start_sample"] = JsonValue::make_number(static_cast<double>(event.start_sample));
      body["end_sample"] = JsonValue::make_number(static_cast<double>(event.end_sample));
      body["epoch"] = JsonValue::make_number(static_cast<double>(event.epoch));
    }
    diis::ipc::send_frame(fd, diis::ipc::dump_object(body));
  }
}

const char* state_name(SessionState state) {
  switch (state) {
    case SessionState::IDLE: return "IDLE";
    case SessionState::PRIMED: return "PRIMED";
    case SessionState::CLAIMED: return "CLAIMED";
    case SessionState::FINALIZING: return "FINALIZING";
    case SessionState::CLOSED: return "CLOSED";
  }
  return "UNKNOWN";
}

struct Connection {
  int fd = -1;
  AsrSession session;
  bool has_deadline = false;
  std::chrono::steady_clock::time_point deadline;

  Connection(int socket_fd, IAsrEngine* engine) : fd(socket_fd), session(engine) {}
};

bool handle_ring(Connection& conn, const JsonObject& request) {
  std::uint64_t capacity = 512;
  std::uint64_t ring_bytes = 0;
  std::string source_id;
  std::uint64_t generation = 0;
  int sample_rate = 48000;
  int channels = 2;
  bool has_fd = false;
  if (!get_u64(request, "capacity", capacity, false, 512) || !get_u64(request, "ring_bytes", ring_bytes, false) ||
      !get_string(request, "source_id", source_id, false) ||
      !get_u64(request, "generation", generation, false) ||
      !get_int(request, "sample_rate", sample_rate, false, 48000) ||
      !get_int(request, "channels", channels, false, 2) || !get_bool(request, "has_fd", has_fd)) {
    reject(conn.fd, request, "INVALID_ARGUMENT", "invalid asr.ring fields");
    return true;
  }
  if (capacity == 0 || (capacity & (capacity - 1)) != 0 || capacity > 65536) {
    reject(conn.fd, request, "INVALID_ARGUMENT", "capacity must be a power of two");
    return true;
  }
  const std::size_t expected_bytes = diis::audio::FrameRing::required_bytes(capacity);
  if (ring_bytes != 0 && ring_bytes != expected_bytes) {
    reject(conn.fd, request, "INVALID_ARGUMENT", "ring_bytes does not match layout");
    return true;
  }

  std::uint64_t ring_pid = 0;
  std::uint64_t ring_fd = 0;
  diis::audio::SharedRing ring;
  if (has_fd) {
    const int received = diis::ipc::recv_fd(conn.fd);
    if (received < 0) {
      reject(conn.fd, request, "INVALID_ARGUMENT", "SCM_RIGHTS fd missing");
      return true;
    }
    ring = diis::audio::attach_shared_ring(received, capacity);
  } else {
    ring = diis::audio::create_shared_ring(capacity);
    ring_pid = static_cast<std::uint64_t>(::getpid());
    ring_fd = static_cast<std::uint64_t>(ring.fd);
  }

  RingConfig config;
  config.source_id = source_id;
  config.generation = generation;
  config.sample_rate = sample_rate;
  config.channels = channels;
  std::string error;
  if (!conn.session.attach_ring(std::move(ring), config, &error)) {
    reject(conn.fd, request, "INVALID_ARGUMENT", error);
    return true;
  }

  JsonObject body;
  body["ring_bytes"] = JsonValue::make_number(static_cast<double>(expected_bytes));
  body["capacity"] = JsonValue::make_number(static_cast<double>(capacity));
  body["ring_pid"] = JsonValue::make_number(static_cast<double>(ring_pid));
  body["ring_fd"] = JsonValue::make_number(static_cast<double>(ring_fd));
  body["source_id"] = JsonValue::make_string(source_id);
  body["generation"] = JsonValue::make_number(static_cast<double>(generation));
  body["sample_rate"] = JsonValue::make_number(static_cast<double>(sample_rate));
  body["channels"] = JsonValue::make_number(static_cast<double>(channels));
  write_ring_layout(current_ring_layout(), body);
  respond(conn.fd, "asr.ring_ok", request, std::move(body));
  return true;
}

bool handle_request(Connection& conn, const JsonObject& request, bool& should_close) {
  std::string type;
  if (!get_string(request, "type", type)) {
    reject(conn.fd, request, "INVALID_ARGUMENT", "type required");
    return true;
  }

  if (type == "asr.open") {
    std::string session_id;
    std::uint64_t epoch = 0;
    std::string language;
    if (!get_string(request, "session_id", session_id) || !get_u64(request, "epoch", epoch) ||
        !get_string(request, "language", language, false)) {
      reject(conn.fd, request, "INVALID_ARGUMENT", "invalid asr.open fields");
      return true;
    }
    std::string error;
    if (!conn.session.open(session_id, epoch, &error)) {
      reject(conn.fd, request, "INVALID_ARGUMENT", error);
      return true;
    }
    JsonObject body;
    body["session_id"] = JsonValue::make_string(session_id);
    body["epoch"] = JsonValue::make_number(static_cast<double>(epoch));
    respond(conn.fd, "asr.opened", request, std::move(body));
    return true;
  }

  if (type == "asr.ring") return handle_ring(conn, request);

  if (type == "asr.prime") {
    conn.session.prime();
    JsonObject body;
    body["preroll_frames"] = JsonValue::make_number(0);
    respond(conn.fd, "asr.primed", request, std::move(body));
    return true;
  }

  if (type == "asr.claim") {
    std::string utterance_id;
    if (!get_string(request, "utterance_id", utterance_id)) {
      reject(conn.fd, request, "INVALID_ARGUMENT", "utterance_id required");
      return true;
    }
    std::string error;
    if (!conn.session.claim(utterance_id, &error)) {
      reject(conn.fd, request, "INVALID_ARGUMENT", error);
      return true;
    }
    JsonObject body;
    body["utterance_id"] = JsonValue::make_string(utterance_id);
    respond(conn.fd, "asr.claimed", request, std::move(body));
    return true;
  }

  if (type == "asr.push") {
    FramePush push;
    int byte_length = 0;
    std::uint64_t monotonic = 0;
    bool discontinuity = false;
    if (!get_u64(request, "sequence", push.sequence) || !get_u64(request, "start_sample", push.start_sample) ||
        !get_u64(request, "end_sample", push.end_sample) ||
        !get_u64(request, "monotonic_timestamp_ns", monotonic, false, 0) ||
        !get_u64(request, "generation", push.generation) || !get_int(request, "byte_length", byte_length) ||
        !get_bool(request, "discontinuity", discontinuity) || byte_length <= 0) {
      reject(conn.fd, request, "INVALID_ARGUMENT", "invalid asr.push fields");
      return true;
    }
    push.monotonic_timestamp_ns = monotonic;
    push.discontinuity = discontinuity;
    push.byte_length = static_cast<std::uint32_t>(byte_length);

    const PushResult result = conn.session.push(push);
    send_events(conn.fd, conn.session.drain_events());
    if (result == PushResult::Accepted) {
      respond(conn.fd, "asr.accepted", request, JsonObject{});
    } else if (result == PushResult::Backpressure) {
      respond(conn.fd, "asr.backpressure", request, JsonObject{});
    } else if (result == PushResult::Rejected) {
      reject(conn.fd, request, "STALE_EPOCH", "frame rejected at service entry");
    } else {
      reject(conn.fd, request, "INVALID_ARGUMENT",
             std::string("push ignored in state ") + state_name(conn.session.state()));
    }
    return true;
  }

  if (type == "asr.finalize") {
    std::string utterance_id;
    std::uint64_t timeout_ms = 3000;
    if (!get_string(request, "utterance_id", utterance_id) ||
        !get_u64(request, "timeout_ms", timeout_ms, false, 3000)) {
      reject(conn.fd, request, "INVALID_ARGUMENT", "invalid asr.finalize fields");
      return true;
    }
    if (timeout_ms > 60000) timeout_ms = 60000;
    const auto result = conn.session.finalize(utterance_id);
    send_events(conn.fd, conn.session.drain_events());
    if (result == AsrSession::FinalizeResult::Final) {
      JsonObject body;
      body["status"] = JsonValue::make_string("final");
      respond(conn.fd, "asr.finalize_ack", request, std::move(body));
    } else if (result == AsrSession::FinalizeResult::Pending) {
      conn.has_deadline = true;
      conn.deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
      JsonObject body;
      body["status"] = JsonValue::make_string("pending");
      respond(conn.fd, "asr.finalize_ack", request, std::move(body));
    } else {
      reject(conn.fd, request, "INVALID_ARGUMENT", "finalize requires a claimed utterance");
    }
    return true;
  }

  if (type == "asr.release") {
    conn.session.release();
    respond(conn.fd, "asr.released", request, JsonObject{});
    return true;
  }

  if (type == "asr.reset") {
    conn.session.reset();
    respond(conn.fd, "asr.reset", request, JsonObject{});
    return true;
  }

  if (type == "asr.stats") {
    const auto& stats = conn.session.stats();
    JsonObject body;
    body["partial_count"] = JsonValue::make_number(static_cast<double>(stats.partial_count));
    body["final_count"] = JsonValue::make_number(static_cast<double>(stats.final_count));
    body["error_count"] = JsonValue::make_number(static_cast<double>(stats.error_count));
    body["finalize_timeout_count"] =
        JsonValue::make_number(static_cast<double>(stats.finalize_timeout_count));
    body["rejected_stale_frames"] =
        JsonValue::make_number(static_cast<double>(stats.rejected_stale_frames));
    body["backpressure_count"] = JsonValue::make_number(static_cast<double>(stats.backpressure_count));
    body["ring_overflows"] = JsonValue::make_number(static_cast<double>(stats.ring_overflows));
    body["engine_restarts"] = JsonValue::make_number(static_cast<double>(stats.engine_restarts));
    body["resample_ratio"] = JsonValue::make_number(static_cast<double>(stats.resample_ratio));
    body["ignored_events"] = JsonValue::make_number(static_cast<double>(stats.ignored_events));
    body["state"] = JsonValue::make_string(state_name(conn.session.state()));
    respond(conn.fd, "asr.stats", request, std::move(body));
    return true;
  }

  if (type == "asr.close") {
    conn.session.close();
    respond(conn.fd, "asr.closed", request, JsonObject{});
    should_close = true;
    return true;
  }

  reject(conn.fd, request, "UNSUPPORTED", "unknown request type: " + type);
  return true;
}

void serve_connection(int fd, IAsrEngine* engine) {
  std::string hello;
  if (!diis::ipc::recv_frame(fd, hello)) return;
  const auto ack = diis::ipc::negotiate_hello(hello);
  diis::ipc::send_frame(fd, diis::ipc::hello_ack_to_json(ack));
  if (!ack.accepted) return;

  Connection conn(fd, engine);
  bool should_close = false;
  while (!should_close) {
    int timeout_ms = -1;
    if (conn.has_deadline) {
      const auto now = std::chrono::steady_clock::now();
      if (now >= conn.deadline) {
        conn.session.abort_finalize();
        send_events(fd, conn.session.drain_events());
        conn.has_deadline = false;
        continue;
      }
      timeout_ms = static_cast<int>(
          std::chrono::duration_cast<std::chrono::milliseconds>(conn.deadline - now).count());
      if (timeout_ms < 1) timeout_ms = 1;
    }

    pollfd pfd{fd, POLLIN, 0};
    const int ready = ::poll(&pfd, 1, timeout_ms);
    if (ready < 0) break;
    if (ready == 0) continue;
    if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) break;

    std::string payload;
    if (!diis::ipc::recv_frame(fd, payload)) break;
    JsonObject request;
    std::string error;
    if (!diis::ipc::parse_object(payload, request, error)) {
      JsonObject body;
      body["code"] = JsonValue::make_string("INVALID_ARGUMENT");
      body["message"] = JsonValue::make_string("malformed JSON: " + error);
      body["type"] = JsonValue::make_string("asr.rejected");
      diis::ipc::send_frame(fd, diis::ipc::dump_object(body));
      continue;
    }
    if (!handle_request(conn, request, should_close)) break;
  }
}

}  // namespace

int run_service(const ServiceOptions& options) {
  if (options.socket_path.empty()) {
    std::fprintf(stderr, "diis-asr-service: --socket is required\n");
    return 2;
  }
  FakeAsrEngine engine;
  if (!engine.init(options.engine)) {
    std::fprintf(stderr, "diis-asr-service: invalid engine config\n");
    return 2;
  }

  diis::ipc::UnixControlServer server;
  std::string error;
  if (!server.listen(options.socket_path, error, 0700)) {
    std::fprintf(stderr, "diis-asr-service: listen failed: %s\n", error.c_str());
    return 1;
  }
  std::printf("LISTENING %s\n", options.socket_path.c_str());
  std::fflush(stdout);

  for (;;) {
    uid_t uid = 0;
    gid_t gid = 0;
    const int fd = server.accept_peer(uid, gid, error);
    if (fd < 0) {
      if (error == "not listening") break;
      std::fprintf(stderr, "diis-asr-service: accept failed: %s\n", error.c_str());
      continue;
    }
    serve_connection(fd, &engine);
    ::close(fd);
  }
  return 0;
}

}  // namespace diis::asr
