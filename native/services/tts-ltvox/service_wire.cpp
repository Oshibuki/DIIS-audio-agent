#include "service_wire.h"

#include <cmath>
#include <utility>

#include "uds.h"

namespace diis::tts {

using diis::ipc::JsonObject;
using diis::ipc::JsonValue;

bool get_string(const JsonObject& object, const char* key, std::string& out, bool required) {
  const auto it = object.find(key);
  if (it == object.end()) return !required;
  if (it->second.type != JsonValue::Type::String) return false;
  out = it->second.text;
  return true;
}

bool get_u64(const JsonObject& object, const char* key, std::uint64_t& out, bool required,
             std::uint64_t fallback) {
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

bool get_int(const JsonObject& object, const char* key, int& out, bool required, int fallback) {
  std::uint64_t value = 0;
  if (!get_u64(object, key, value, required, static_cast<std::uint64_t>(fallback))) return false;
  if (value > 1000000) return false;
  out = static_cast<int>(value);
  return true;
}

bool get_bool(const JsonObject& object, const char* key, bool& out, bool fallback) {
  const auto it = object.find(key);
  if (it == object.end()) {
    out = fallback;
    return true;
  }
  if (it->second.type != JsonValue::Type::Bool) return false;
  out = it->second.boolean;
  return true;
}

namespace {

bool request_id_of(const JsonObject& object, JsonObject& out) {
  const auto it = object.find("request_id");
  if (it == object.end()) return false;
  out["request_id"] = it->second;
  return true;
}

}  // namespace

void respond(int fd, const char* type, const JsonObject& request, JsonObject body) {
  body["type"] = JsonValue::make_string(type);
  request_id_of(request, body);
  diis::ipc::send_frame(fd, diis::ipc::dump_object(body));
}

void reject(int fd, const JsonObject& request, const std::string& code,
            const std::string& message) {
  JsonObject body;
  body["code"] = JsonValue::make_string(code);
  body["message"] = JsonValue::make_string(message);
  respond(fd, "tts.rejected", request, std::move(body));
}

void send_events(int fd, const std::vector<SessionEvent>& events) {
  for (const auto& event : events) {
    JsonObject body;
    body["epoch"] = JsonValue::make_number(static_cast<double>(event.epoch));
    switch (event.kind) {
      case SessionEvent::Kind::AudioReady:
        // PCM never travels here: byte_length plus the ring write position is
        // the data-plane reference the TS client pops (docs/03 §事件信封).
        body["type"] = JsonValue::make_string("tts.audio_ready");
        body["segment_id"] = JsonValue::make_string(event.segment_id);
        body["revision"] = JsonValue::make_number(static_cast<double>(event.revision));
        body["chunk_index"] = JsonValue::make_number(static_cast<double>(event.chunk_index));
        body["byte_length"] = JsonValue::make_number(static_cast<double>(event.byte_length));
        body["ring_write_pos"] = JsonValue::make_number(static_cast<double>(event.ring_write_pos));
        break;
      case SessionEvent::Kind::SegmentDone:
        body["type"] = JsonValue::make_string("tts.segment_done");
        body["segment_id"] = JsonValue::make_string(event.segment_id);
        body["revision"] = JsonValue::make_number(static_cast<double>(event.revision));
        break;
      case SessionEvent::Kind::Error:
        body["type"] = JsonValue::make_string("tts.error");
        body["segment_id"] = JsonValue::make_string(event.segment_id);
        body["error_code"] = JsonValue::make_string(event.error_code);
        body["error_message"] = JsonValue::make_string(event.error_message);
        body["retryable"] = JsonValue::make_bool(event.retryable);
        break;
      case SessionEvent::Kind::Ended:
        // Control-plane stream terminator only: it is not one of the three frozen
        // `TtsEvent` variants, and it carries no PCM (docs/20 §tts.end).
        body["type"] = JsonValue::make_string("tts.ended");
        break;
    }
    diis::ipc::send_frame(fd, diis::ipc::dump_object(body));
  }
}

const char* state_name(SessionState state) {
  switch (state) {
    case SessionState::IDLE: return "IDLE";
    case SessionState::GENERATING: return "GENERATING";
    case SessionState::COMPLETE: return "COMPLETE";
    case SessionState::CANCELLED: return "CANCELLED";
    case SessionState::FAILED: return "FAILED";
    case SessionState::CLOSED: return "CLOSED";
  }
  return "CLOSED";
}

}  // namespace diis::tts
