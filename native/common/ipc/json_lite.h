#pragma once

#include <map>
#include <string>

namespace diis::ipc {

// Minimal flat-object JSON model. The control plane only needs scalar fields
// for hello/ack and simple commands; PCM never travels as JSON.
struct JsonValue {
  enum class Type { Null, Bool, Number, String };

  Type type = Type::Null;
  bool boolean = false;
  double number = 0.0;
  std::string text;

  static JsonValue make_bool(bool value);
  static JsonValue make_number(double value);
  static JsonValue make_string(std::string value);
};

using JsonObject = std::map<std::string, JsonValue>;

bool parse_object(const std::string& input, JsonObject& out, std::string& error);
std::string dump_object(const JsonObject& object);

}  // namespace diis::ipc
