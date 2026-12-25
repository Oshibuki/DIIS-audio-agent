#include <cstdint>
#include <string>
#include <vector>

#include "framing.h"
#include "handshake.h"
#include "json_lite.h"
#include "test_framework.h"

using namespace diis::ipc;

TEST(framing_matches_ts_layout) {
  const std::string body = "{\"a\":1}";
  const auto frame = encode_frame(body);
  CHECK_EQ(frame.size(), body.size() + 4);
  CHECK_EQ(static_cast<int>(frame[0]), 0);
  CHECK_EQ(static_cast<int>(frame[1]), 0);
  CHECK_EQ(static_cast<int>(frame[2]), 0);
  CHECK_EQ(static_cast<int>(frame[3]), static_cast<int>(body.size()));
  CHECK(std::string(reinterpret_cast<const char*>(frame.data() + 4), body.size()) == body);
}

TEST(framing_decoder_handles_partial_and_multiple) {
  const auto f1 = encode_frame("{\"x\":1}");
  const auto f2 = encode_frame("{\"y\":2}");
  std::vector<std::uint8_t> stream(f1);
  stream.insert(stream.end(), f2.begin(), f2.end());

  FrameDecoder decoder;
  auto first = decoder.push(stream.data(), 3);
  CHECK_EQ(first.size(), std::size_t{0});
  auto rest = decoder.push(stream.data() + 3, stream.size() - 3);
  CHECK_EQ(rest.size(), std::size_t{2});
  CHECK(rest[0] == "{\"x\":1}");
  CHECK(rest[1] == "{\"y\":2}");
  CHECK_EQ(decoder.buffered_bytes(), std::size_t{0});
}

TEST(json_roundtrip_scalars) {
  JsonObject object;
  object["s"] = JsonValue::make_string("v");
  object["n"] = JsonValue::make_number(3);
  object["b"] = JsonValue::make_bool(true);
  const std::string text = dump_object(object);

  JsonObject parsed;
  std::string error;
  CHECK(parse_object(text, parsed, error));
  CHECK_EQ(parsed["s"].text, std::string{"v"});
  CHECK_EQ(parsed["n"].number, 3.0);
  CHECK(parsed["b"].boolean);
}

TEST(hello_accepts_valid_message) {
  const auto ack = negotiate_hello(
      "{\"protocol_version\":\"0.3\",\"schema_revision\":1,\"role\":\"voice-runtime\"}");
  CHECK(ack.accepted);
  CHECK_EQ(ack.protocol_version, std::string{"0.3"});
  CHECK_EQ(ack.schema_revision, 1);
}

TEST(hello_rejects_version_mismatch) {
  const auto ack = negotiate_hello(
      "{\"protocol_version\":\"0.4\",\"schema_revision\":1,\"role\":\"voice-runtime\"}");
  CHECK(!ack.accepted);
  CHECK(ack.reason.find("protocol_version mismatch") != std::string::npos);
}

TEST(hello_rejects_future_revision) {
  const auto ack = negotiate_hello(
      "{\"protocol_version\":\"0.3\",\"schema_revision\":2,\"role\":\"voice-runtime\"}");
  CHECK(!ack.accepted);
  CHECK(ack.reason.find("UNSUPPORTED") != std::string::npos);
}

TEST(hello_rejects_missing_role) {
  const auto ack = negotiate_hello("{\"protocol_version\":\"0.3\",\"schema_revision\":1}");
  CHECK(!ack.accepted);
  CHECK(ack.reason.find("role") != std::string::npos);
}

int main() { return diis::test::run_all(); }
