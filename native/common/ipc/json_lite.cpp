#include "json_lite.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>

namespace diis::ipc {

JsonValue JsonValue::make_bool(bool value) {
  JsonValue v;
  v.type = Type::Bool;
  v.boolean = value;
  return v;
}

JsonValue JsonValue::make_number(double value) {
  JsonValue v;
  v.type = Type::Number;
  v.number = value;
  return v;
}

JsonValue JsonValue::make_string(std::string value) {
  JsonValue v;
  v.type = Type::String;
  v.text = std::move(value);
  return v;
}

namespace {

struct Parser {
  const std::string& input;
  std::size_t pos = 0;
  std::string error;

  void skip_ws() {
    while (pos < input.size()) {
      const char c = input[pos];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        ++pos;
      } else {
        break;
      }
    }
  }

  bool fail(std::string message) {
    error = std::move(message);
    return false;
  }

  bool parse_string(std::string& out) {
    if (pos >= input.size() || input[pos] != '"') return fail("expected string");
    ++pos;
    while (pos < input.size()) {
      const char c = input[pos++];
      if (c == '"') return true;
      if (c != '\\') {
        out.push_back(c);
        continue;
      }
      if (pos >= input.size()) return fail("bad escape");
      const char e = input[pos++];
      switch (e) {
        case '"': out.push_back('"'); break;
        case '\\': out.push_back('\\'); break;
        case '/': out.push_back('/'); break;
        case 'b': out.push_back('\b'); break;
        case 'f': out.push_back('\f'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        case 'u': {
          if (pos + 4 > input.size()) return fail("bad unicode escape");
          unsigned code = 0;
          for (int k = 0; k < 4; ++k) {
            const char h = input[pos++];
            code <<= 4;
            if (h >= '0' && h <= '9') code |= static_cast<unsigned>(h - '0');
            else if (h >= 'a' && h <= 'f') code |= static_cast<unsigned>(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') code |= static_cast<unsigned>(h - 'A' + 10);
            else return fail("bad hex");
          }
          if (code < 0x80) out.push_back(static_cast<char>(code));
          else out.push_back('?');
          break;
        }
        default: return fail("bad escape");
      }
    }
    return fail("unterminated string");
  }

  bool parse_number(double& out) {
    const std::size_t start = pos;
    if (pos < input.size() && (input[pos] == '-' || input[pos] == '+')) ++pos;
    while (pos < input.size()) {
      const char c = input[pos];
      if ((c >= '0' && c <= '9') || c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-') {
        ++pos;
      } else {
        break;
      }
    }
    if (pos == start) return fail("expected number");
    try {
      out = std::stod(input.substr(start, pos - start));
    } catch (...) {
      return fail("bad number");
    }
    return true;
  }

  bool parse_value(JsonValue& value) {
    skip_ws();
    if (pos >= input.size()) return fail("unexpected end");
    const char c = input[pos];
    if (c == '"') {
      std::string text;
      if (!parse_string(text)) return false;
      value = JsonValue::make_string(std::move(text));
      return true;
    }
    if (c == 't') {
      if (input.compare(pos, 4, "true") == 0) { pos += 4; value = JsonValue::make_bool(true); return true; }
      return fail("bad literal");
    }
    if (c == 'f') {
      if (input.compare(pos, 5, "false") == 0) { pos += 5; value = JsonValue::make_bool(false); return true; }
      return fail("bad literal");
    }
    if (c == 'n') {
      if (input.compare(pos, 4, "null") == 0) { pos += 4; value = JsonValue{}; return true; }
      return fail("bad literal");
    }
    double number = 0.0;
    if (!parse_number(number)) return false;
    value = JsonValue::make_number(number);
    return true;
  }

  bool parse_object(JsonObject& out) {
    skip_ws();
    if (pos >= input.size() || input[pos] != '{') return fail("expected object");
    ++pos;
    skip_ws();
    if (pos < input.size() && input[pos] == '}') { ++pos; return true; }
    while (true) {
      skip_ws();
      std::string key;
      if (!parse_string(key)) return false;
      skip_ws();
      if (pos >= input.size() || input[pos] != ':') return fail("expected colon");
      ++pos;
      JsonValue value;
      if (!parse_value(value)) return false;
      out[key] = std::move(value);
      skip_ws();
      if (pos >= input.size()) return fail("unexpected end");
      if (input[pos] == ',') { ++pos; continue; }
      if (input[pos] == '}') { ++pos; return true; }
      return fail("expected , or }");
    }
  }
};

void dump_string(std::ostringstream& out, const std::string& value) {
  out << '"';
  for (char c : value) {
    switch (c) {
      case '"': out << "\\\""; break;
      case '\\': out << "\\\\"; break;
      case '\b': out << "\\b"; break;
      case '\f': out << "\\f"; break;
      case '\n': out << "\\n"; break;
      case '\r': out << "\\r"; break;
      case '\t': out << "\\t"; break;
      default: out << c; break;
    }
  }
  out << '"';
}

}  // namespace

bool parse_object(const std::string& input, JsonObject& out, std::string& error) {
  Parser parser{input, 0, std::string{}};
  JsonObject object;
  if (!parser.parse_object(object)) {
    error = parser.error;
    return false;
  }
  parser.skip_ws();
  if (parser.pos != input.size()) {
    error = "trailing data";
    return false;
  }
  out = std::move(object);
  return true;
}

std::string dump_object(const JsonObject& object) {
  std::ostringstream out;
  out << '{';
  bool first = true;
  for (const auto& [key, value] : object) {
    if (!first) out << ',';
    first = false;
    dump_string(out, key);
    out << ':';
    switch (value.type) {
      case JsonValue::Type::Null: out << "null"; break;
      case JsonValue::Type::Bool: out << (value.boolean ? "true" : "false"); break;
      case JsonValue::Type::Number: {
        if (std::isfinite(value.number) && value.number == std::floor(value.number) &&
            std::fabs(value.number) < 9e15) {
          out << static_cast<long long>(value.number);
        } else {
          char buf[32];
          std::snprintf(buf, sizeof(buf), "%.17g", value.number);
          out << buf;
        }
        break;
      }
      case JsonValue::Type::String: dump_string(out, value.text); break;
    }
  }
  out << '}';
  return out.str();
}

}  // namespace diis::ipc
