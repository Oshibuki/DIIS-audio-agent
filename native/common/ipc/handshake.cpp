#include "handshake.h"

#include <cmath>

#include "json_lite.h"

namespace diis::ipc {
namespace {

HelloAck reject(const std::string& reason) {
  HelloAck ack;
  ack.protocol_version = "0.3";
  ack.accepted = false;
  ack.reason = reason;
  return ack;
}

}  // namespace

HelloAck negotiate_hello(const std::string& json, int local_revision) {
  JsonObject object;
  std::string error;
  if (!parse_object(json, object, error)) {
    return reject("INVALID_ARGUMENT: hello must be a JSON object (" + error + ")");
  }

  const auto version = object.find("protocol_version");
  if (version == object.end() || version->second.type != JsonValue::Type::String) {
    return reject("INVALID_ARGUMENT: protocol_version required");
  }
  if (version->second.text != "0.3") {
    return reject("INVALID_ARGUMENT: protocol_version mismatch (expected \"0.3\")");
  }

  const auto revision = object.find("schema_revision");
  if (revision == object.end() || revision->second.type != JsonValue::Type::Number ||
      !std::isfinite(revision->second.number) ||
      revision->second.number != std::floor(revision->second.number) ||
      revision->second.number < 1) {
    return reject("INVALID_ARGUMENT: schema_revision must be a positive integer");
  }
  if (static_cast<int>(revision->second.number) > local_revision) {
    return reject("UNSUPPORTED: producer schema_revision " +
                  std::to_string(static_cast<int>(revision->second.number)) +
                  " > consumer " + std::to_string(local_revision) + "; upgrade required");
  }

  const auto role = object.find("role");
  if (role == object.end() || role->second.type != JsonValue::Type::String ||
      role->second.text.empty()) {
    return reject("INVALID_ARGUMENT: role required");
  }

  HelloAck ack;
  ack.protocol_version = "0.3";
  ack.schema_revision = local_revision;
  ack.accepted = true;
  return ack;
}

std::string hello_ack_to_json(const HelloAck& ack) {
  JsonObject object;
  object["protocol_version"] = JsonValue::make_string(ack.protocol_version);
  object["schema_revision"] = JsonValue::make_number(static_cast<double>(ack.schema_revision));
  object["accepted"] = JsonValue::make_bool(ack.accepted);
  if (!ack.reason.empty()) object["reason"] = JsonValue::make_string(ack.reason);
  return dump_object(object);
}

}  // namespace diis::ipc
