#include "connection.h"

#include <poll.h>
#include <unistd.h>

#include <cstdint>
#include <string>
#include <utility>

#include "fd_pass.h"
#include "frame_ring.h"
#include "handshake.h"
#include "json_lite.h"
#include "ring_layout.h"
#include "service_wire.h"
#include "session.h"
#include "shared_ring.h"
#include "uds.h"

namespace diis::tts {
namespace {

using diis::ipc::JsonObject;
using diis::ipc::JsonValue;

struct Connection {
  int fd = -1;
  TtsSession session;

  Connection(int socket_fd, ITtsEngine* engine) : fd(socket_fd), session(engine) {}
};

void handle_ring(Connection& conn, const JsonObject& request) {
  std::uint64_t capacity = 256;
  std::uint64_t ring_bytes = 0;
  std::uint64_t generation = 1;
  bool has_fd = false;
  if (!get_u64(request, "capacity", capacity, false, 256) ||
      !get_u64(request, "ring_bytes", ring_bytes, false) ||
      !get_u64(request, "generation", generation, false, 1) ||
      !get_bool(request, "has_fd", has_fd)) {
    reject(conn.fd, request, "INVALID_ARGUMENT", "invalid tts.ring fields");
    return;
  }
  if (capacity == 0 || (capacity & (capacity - 1)) != 0 || capacity > 65536) {
    reject(conn.fd, request, "INVALID_ARGUMENT", "capacity must be a power of two <= 65536");
    return;
  }
  const std::size_t expected_bytes = diis::audio::FrameRing::required_bytes(capacity);
  if (ring_bytes != 0 && ring_bytes != expected_bytes) {
    reject(conn.fd, request, "INVALID_ARGUMENT", "ring_bytes does not match layout");
    return;
  }

  std::uint64_t ring_pid = 0;
  std::uint64_t ring_fd = 0;
  diis::audio::SharedRing ring;
  if (has_fd) {
    const int received = diis::ipc::recv_fd(conn.fd);
    if (received < 0) {
      reject(conn.fd, request, "INVALID_ARGUMENT", "SCM_RIGHTS fd missing");
      return;
    }
    ring = diis::audio::attach_shared_ring(received, capacity);
  } else {
    // Service-owned memfd: the Node client attaches via /proc/<pid>/fd/<fd>
    // (docs/20 §ring 附着路径 — same mechanism as the ASR plane, reversed
    // roles: here the service is the producer).
    ring = diis::audio::create_shared_ring(capacity);
    ring_pid = static_cast<std::uint64_t>(::getpid());
    ring_fd = static_cast<std::uint64_t>(ring.fd);
  }

  std::string error;
  if (!conn.session.attach_ring(std::move(ring), capacity, generation, error)) {
    reject(conn.fd, request, "INVALID_ARGUMENT", error);
    return;
  }

  JsonObject body;
  body["ring_bytes"] = JsonValue::make_number(static_cast<double>(expected_bytes));
  body["capacity"] = JsonValue::make_number(static_cast<double>(capacity));
  body["ring_pid"] = JsonValue::make_number(static_cast<double>(ring_pid));
  body["ring_fd"] = JsonValue::make_number(static_cast<double>(ring_fd));
  body["generation"] = JsonValue::make_number(static_cast<double>(generation));
  body["sample_rate"] = JsonValue::make_number(static_cast<double>(conn.session.params().sample_rate));
  body["channels"] = JsonValue::make_number(static_cast<double>(conn.session.params().channels));
  write_ring_layout(current_ring_layout(), body);
  respond(conn.fd, "tts.ring_ok", request, std::move(body));
  return;
}

// Every branch either responds (tts.*_ok/_accepted/_rejected/_ack) or sets
// should_close; the boolean used to be the only return channel, but closing is
// driven exclusively by should_close + the poll loop, so the return value is void
// (docs/20 §控制面协议).
void handle_request(Connection& conn, const JsonObject& request, bool& should_close) {
  std::string type;
  if (!get_string(request, "type", type)) {
    // A frame with no interpretable `type` is an ignored message, not a handled
    // request (docs/20 §诊断指标 `ignored_message_count`).
    conn.session.record_ignored_message();
    reject(conn.fd, request, "INVALID_ARGUMENT", "type required");
    return;
  }

  if (type == "tts.open") {
    OpenParams params;
    // Absent optional fields keep the OpenParams struct defaults
    // (voice ltvox-01, style 1, zh-CN, 16000/1/s16le).
    if (!get_string(request, "session_id", params.session_id) ||
        !get_u64(request, "epoch", params.epoch) ||
        !get_string(request, "voice_id", params.voice_id, false) ||
        !get_int(request, "style", params.style, false, 1) ||
        !get_string(request, "language", params.language, false) ||
        !get_int(request, "sample_rate", params.sample_rate, false, kEngineNativeSampleRate) ||
        !get_int(request, "channels", params.channels, false, 1) ||
        !get_string(request, "format", params.format, false)) {
      reject(conn.fd, request, "INVALID_ARGUMENT", "invalid tts.open fields");
      return;
    }
    std::string error;
    const OpenResult result = conn.session.open(params, error);
    if (result == OpenResult::Unsupported) {
      reject(conn.fd, request, "UNSUPPORTED", error);
      return;
    }
    if (result != OpenResult::Ok) {
      reject(conn.fd, request, "INVALID_ARGUMENT", error);
      return;
    }
    const auto& bound = conn.session.params();
    JsonObject body;
    body["session_id"] = JsonValue::make_string(bound.session_id);
    body["epoch"] = JsonValue::make_number(static_cast<double>(bound.epoch));
    body["voice_id"] = JsonValue::make_string(bound.voice_id);
    body["style"] = JsonValue::make_number(static_cast<double>(bound.style));
    body["sample_rate"] = JsonValue::make_number(static_cast<double>(bound.sample_rate));
    body["channels"] = JsonValue::make_number(static_cast<double>(bound.channels));
    body["format"] = JsonValue::make_string(bound.format);
    respond(conn.fd, "tts.opened", request, std::move(body));
    return;
  }

  if (type == "tts.ring") {
    handle_ring(conn, request);
    return;
  }

  if (type == "tts.speak") {
    SegmentRequest segment;
    if (!get_string(request, "segment_id", segment.segment_id) ||
        !get_u64(request, "revision", segment.revision) ||
        !get_string(request, "text", segment.text) ||
        !get_bool(request, "final", segment.is_final) ||
        !get_u64(request, "attempt_id", segment.attempt_id, false, 0)) {
      reject(conn.fd, request, "INVALID_ARGUMENT", "invalid tts.speak fields");
      return;
    }
    std::string error;
    // Every reject here is a parameter/contract violation (docs/20 §tts.speak).
    // attempt_id is optional: a client that generates one gets it validated for
    // strict increase, otherwise the service allocates the next id.
    if (conn.session.speak(segment, error) != SpeakResult::Accepted) {
      reject(conn.fd, request, "INVALID_ARGUMENT", error);
      return;
    }
    JsonObject body;
    body["segment_id"] = JsonValue::make_string(segment.segment_id);
    body["revision"] = JsonValue::make_number(static_cast<double>(segment.revision));
    respond(conn.fd, "tts.speak_accepted", request, std::move(body));
    // Worker wakes only after the accepted frame is on the wire, so every
    // audio_ready/segment_done event follows its response (docs/20 §speak).
    conn.session.start_pending_job();
    return;
  }

  if (type == "tts.stats") {
    const auto& stats = conn.session.stats();
    JsonObject body;
    body["state"] = JsonValue::make_string(state_name(conn.session.state()));
    body["speak_accepted_count"] =
        JsonValue::make_number(static_cast<double>(stats.speak_accepted_count));
    body["audio_chunk_count"] = JsonValue::make_number(static_cast<double>(stats.audio_chunk_count));
    body["bytes_published"] = JsonValue::make_number(static_cast<double>(stats.bytes_published));
    body["segment_done_count"] = JsonValue::make_number(static_cast<double>(stats.segment_done_count));
    body["error_count"] = JsonValue::make_number(static_cast<double>(stats.error_count));
    body["first_chunk_timeout_count"] =
        JsonValue::make_number(static_cast<double>(stats.first_chunk_timeout_count));
    body["inter_chunk_timeout_count"] =
        JsonValue::make_number(static_cast<double>(stats.inter_chunk_timeout_count));
    body["ring_backpressure_count"] =
        JsonValue::make_number(static_cast<double>(stats.ring_backpressure_count));
    body["revision_replaced_count"] =
        JsonValue::make_number(static_cast<double>(stats.revision_replaced_count));
    body["synthesis_abort_attempt_count"] =
        JsonValue::make_number(static_cast<double>(stats.synthesis_abort_attempt_count));
    body["stale_or_discarded_chunk_count"] =
        JsonValue::make_number(static_cast<double>(stats.stale_or_discarded_chunk_count));
    body["end_count"] = JsonValue::make_number(static_cast<double>(stats.end_count));
    body["cancel_count"] = JsonValue::make_number(static_cast<double>(stats.cancel_count));
    body["sink_fault_count"] =
        JsonValue::make_number(static_cast<double>(stats.sink_fault_count));
    body["ignored_message_count"] =
        JsonValue::make_number(static_cast<double>(stats.ignored_message_count));
    body["queued_segment_count"] =
        JsonValue::make_number(static_cast<double>(stats.queued_segment_count));
    body["active_segment_id"] = JsonValue::make_string(stats.active_segment_id);
    body["active_revision"] = JsonValue::make_number(static_cast<double>(stats.active_revision));
    body["active_attempt_id"] = JsonValue::make_number(static_cast<double>(stats.active_attempt_id));
    body["engine_name"] = JsonValue::make_string(stats.engine_name);
    body["voice_id"] = JsonValue::make_string(conn.session.params().voice_id);
    body["style"] = JsonValue::make_number(static_cast<double>(conn.session.params().style));
    body["sample_rate"] = JsonValue::make_number(static_cast<double>(conn.session.params().sample_rate));
    body["channels"] = JsonValue::make_number(static_cast<double>(conn.session.params().channels));
    body["format"] = JsonValue::make_string(conn.session.params().format);
    respond(conn.fd, "tts.stats", request, std::move(body));
    return;
  }

  if (type == "tts.close") {
    conn.session.close();
    respond(conn.fd, "tts.closed", request, JsonObject{});
    should_close = true;
    return;
  }

  if (type == "tts.end") {
    // Submit-window close; the accepted queue keeps draining and the worker emits
    // `tts.ended` once it is empty (docs/20 §tts.end, issue #58).
    std::string error;
    const EndResult result = conn.session.end(error);
    if (result != EndResult::Ok) {
      reject(conn.fd, request, "INVALID_ARGUMENT", error);
      return;
    }
    JsonObject body;
    // `draining` when the accepted queue still has work, `ended` when end() drained
    // an already-empty session and emitted `tts.ended` synchronously (3.2: the ack
    // must not claim "draining" for a stream that is already closed).
    body["status"] =
        JsonValue::make_string(conn.session.ended_emitted() ? "ended" : "draining");
    respond(conn.fd, "tts.end_ack", request, std::move(body));
    // An already-drained session emitted `tts.ended` inside end(); wake the loop so
    // the terminator reaches the client without waiting for another event.
    conn.session.start_pending_job();
    return;
  }

  // Session-level abort (issue #58): cancel flag + attempt fence decide the `-15`
  // mapping, the queue and undispatched events are dropped, and GENERATING moves to
  // CANCELLED. Idempotent: a repeat (or a cancel of a closed session) still acks.
  if (type == "tts.cancel") {
    std::string reason;
    if (!get_string(request, "reason", reason, false)) {
      reject(conn.fd, request, "INVALID_ARGUMENT", "invalid tts.cancel fields");
      return;
    }
    conn.session.cancel();
    respond(conn.fd, "tts.cancelled", request, JsonObject{});
    return;
  }

  // An unrecognised request type is likewise an ignored message (docs/20 §诊断指标).
  conn.session.record_ignored_message();
  reject(conn.fd, request, "UNSUPPORTED", "unknown request type: " + type);
  return;
}

}  // namespace

void serve_connection(int fd, ITtsEngine* engine) {
  std::string hello;
  if (!diis::ipc::recv_frame(fd, hello)) return;
  const auto ack = diis::ipc::negotiate_hello(hello);
  diis::ipc::send_frame(fd, diis::ipc::hello_ack_to_json(ack));
  if (!ack.accepted) return;

  Connection conn(fd, engine);
  bool should_close = false;
  while (!should_close) {
    pollfd pfds[2];
    pfds[0] = pollfd{fd, POLLIN, 0};
    pfds[1] = pollfd{conn.session.event_fd(), POLLIN, 0};
    const int ready = ::poll(pfds, 2, -1);
    if (ready < 0) break;

    if (pfds[1].revents != 0) {
      std::uint64_t counter = 0;
      const ssize_t ignored = ::read(conn.session.event_fd(), &counter, sizeof(counter));
      (void)ignored;
      send_events(fd, conn.session.drain_events());
    }

    if ((pfds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) break;
    if (pfds[0].revents == 0) continue;

    std::string payload;
    if (!diis::ipc::recv_frame(fd, payload)) break;
    JsonObject request;
    std::string error;
    if (!diis::ipc::parse_object(payload, request, error)) {
      // A frame that never parses is an ignored message before it can be a request.
      conn.session.record_ignored_message();
      JsonObject body;
      body["code"] = JsonValue::make_string("INVALID_ARGUMENT");
      body["message"] = JsonValue::make_string("malformed JSON: " + error);
      body["type"] = JsonValue::make_string("tts.rejected");
      diis::ipc::send_frame(fd, diis::ipc::dump_object(body));
      continue;
    }
    handle_request(conn, request, should_close);
  }
  conn.session.close();
}

}  // namespace diis::tts
