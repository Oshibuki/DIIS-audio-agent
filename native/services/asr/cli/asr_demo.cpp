#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "fd_pass.h"
#include "frame_ring.h"
#include "handshake.h"
#include "json_lite.h"
#include "shared_ring.h"
#include "uds.h"

namespace {

using diis::ipc::JsonObject;
using diis::ipc::JsonValue;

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

bool send_request(int fd, const JsonObject& body) {
  return diis::ipc::send_frame(fd, diis::ipc::dump_object(body));
}

bool read_message(int fd, JsonObject& out) {
  std::string payload;
  if (!diis::ipc::recv_frame(fd, payload)) return false;
  std::string error;
  return diis::ipc::parse_object(payload, out, error);
}

std::string field_string(const JsonObject& object, const char* key) {
  const auto it = object.find(key);
  return it != object.end() && it->second.type == JsonValue::Type::String ? it->second.text : "";
}

bool is_event(const JsonObject& message) {
  const std::string type = field_string(message, "type");
  return type == "asr.partial" || type == "asr.final" || type == "asr.error";
}

void print_event(const JsonObject& message) {
  const std::string type = field_string(message, "type");
  if (type == "asr.partial") {
    std::printf("PARTIAL %s\n", field_string(message, "text").c_str());
  } else if (type == "asr.final") {
    std::printf("FINAL   %s\n", field_string(message, "text").c_str());
  } else {
    std::printf("ERROR   %s: %s\n", field_string(message, "error_code").c_str(),
                field_string(message, "error_message").c_str());
  }
  std::fflush(stdout);
}

// Reads until the response carrying `request_id`; returns it and prints events.
bool await_response(int fd, int request_id, JsonObject& response) {
  for (;;) {
    JsonObject message;
    if (!read_message(fd, message)) return false;
    if (is_event(message)) {
      print_event(message);
      continue;
    }
    const auto it = message.find("request_id");
    if (it != message.end() && it->second.type == JsonValue::Type::Number &&
        static_cast<int>(it->second.number) == request_id) {
      response = std::move(message);
      return true;
    }
    print_event(message);
  }
}

JsonObject base_request(const char* type, int request_id) {
  JsonObject body;
  body["type"] = JsonValue::make_string(type);
  body["request_id"] = JsonValue::make_number(request_id);
  return body;
}

void fill_sine(std::int16_t* samples, std::uint64_t first_frame, std::size_t frames) {
  constexpr double kPi = 3.14159265358979323846;
  constexpr double kFrequency = 440.0;
  constexpr double kSampleRate = 48000.0;
  constexpr double kAmplitude = 8000.0;
  for (std::size_t i = 0; i < frames; ++i) {
    const std::uint64_t index = first_frame + i;
    const auto value =
        static_cast<std::int16_t>(std::lround(kAmplitude * std::sin(2.0 * kPi * kFrequency *
                                                                   static_cast<double>(index) / kSampleRate)));
    samples[2 * i] = value;
    samples[2 * i + 1] = value;
  }
}

}  // namespace

int main(int argc, char** argv) {
  std::string socket_path;
  int amount_frames = 50;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--socket" && i + 1 < argc) {
      socket_path = argv[++i];
    } else if (arg == "--frames" && i + 1 < argc) {
      amount_frames = std::atoi(argv[++i]);
    } else {
      std::fprintf(stderr, "usage: %s --socket PATH [--frames N]\n", argv[0]);
      return 2;
    }
  }
  if (socket_path.empty()) {
    std::fprintf(stderr, "usage: %s --socket PATH [--frames N]\n", argv[0]);
    return 2;
  }

  const int fd = connect_control(socket_path);
  if (fd < 0) {
    std::fprintf(stderr, "asr-demo: connect failed\n");
    return 1;
  }

  JsonObject hello;
  hello["protocol_version"] = JsonValue::make_string("0.3");
  hello["schema_revision"] = JsonValue::make_number(1);
  hello["role"] = JsonValue::make_string("voice-runtime");
  if (!send_request(fd, hello)) return 1;
  JsonObject ack;
  if (!read_message(fd, ack) || ack.find("accepted") == ack.end() || !ack["accepted"].boolean) {
    std::fprintf(stderr, "asr-demo: handshake rejected\n");
    return 1;
  }

  JsonObject open = base_request("asr.open", 1);
  open["session_id"] = JsonValue::make_string("demo");
  open["epoch"] = JsonValue::make_number(1);
  open["language"] = JsonValue::make_string("zh-CN");
  if (!send_request(fd, open)) return 1;
  JsonObject response;
  if (!await_response(fd, 1, response)) return 1;

  diis::audio::SharedRing ring = diis::audio::create_shared_ring(64);
  if (ring.region == nullptr) return 1;

  JsonObject ring_request = base_request("asr.ring", 2);
  ring_request["has_fd"] = JsonValue::make_bool(true);
  ring_request["capacity"] = JsonValue::make_number(static_cast<double>(ring.capacity));
  ring_request["ring_bytes"] = JsonValue::make_number(static_cast<double>(ring.bytes));
  ring_request["source_id"] = JsonValue::make_string("demo-mic");
  ring_request["generation"] = JsonValue::make_number(1);
  ring_request["sample_rate"] = JsonValue::make_number(48000);
  ring_request["channels"] = JsonValue::make_number(2);
  if (!send_request(fd, ring_request) || !diis::ipc::send_fd(fd, ring.fd)) return 1;
  if (!await_response(fd, 2, response)) return 1;
  if (field_string(response, "type") != "asr.ring_ok") {
    std::fprintf(stderr, "asr-demo: ring rejected: %s\n", field_string(response, "message").c_str());
    return 1;
  }

  JsonObject claim = base_request("asr.claim", 3);
  claim["utterance_id"] = JsonValue::make_string("u1");
  if (!send_request(fd, claim) || !await_response(fd, 3, response)) return 1;

  diis::audio::FrameRing frames(ring.region, ring.capacity);
  std::vector<std::int16_t> pcm(480 * 2);
  for (int frame = 0; frame < amount_frames; ++frame) {
    fill_sine(pcm.data(), static_cast<std::uint64_t>(frame) * 480, 480);
    diis::audio::FrameHeader header{};
    header.generation = 1;
    header.sequence = static_cast<std::uint64_t>(frame);
    header.start_sample = static_cast<std::uint64_t>(frame) * 480;
    header.end_sample = header.start_sample + 480;
    header.monotonic_timestamp_ns = static_cast<std::uint64_t>(frame) * 10000000ULL;
    header.sample_rate = 48000;
    header.channels = 2;
    header.format = diis::audio::AudioFormat::S16LE;
    header.discontinuity = false;
    if (!frames.push(header, pcm.data(), pcm.size() * sizeof(std::int16_t))) return 1;

    JsonObject push = base_request("asr.push", 4 + frame);
    push["sequence"] = JsonValue::make_number(static_cast<double>(header.sequence));
    push["start_sample"] = JsonValue::make_number(static_cast<double>(header.start_sample));
    push["end_sample"] = JsonValue::make_number(static_cast<double>(header.end_sample));
    push["monotonic_timestamp_ns"] = JsonValue::make_number(static_cast<double>(header.monotonic_timestamp_ns));
    push["generation"] = JsonValue::make_number(1);
    push["discontinuity"] = JsonValue::make_bool(false);
    push["byte_length"] = JsonValue::make_number(static_cast<double>(pcm.size() * sizeof(std::int16_t)));
    if (!send_request(fd, push) || !await_response(fd, 4 + frame, response)) return 1;
    if (field_string(response, "type") != "asr.accepted") {
      std::fprintf(stderr, "asr-demo: push rejected: %s\n", field_string(response, "message").c_str());
      return 1;
    }
  }

  JsonObject finalize = base_request("asr.finalize", 1000);
  finalize["utterance_id"] = JsonValue::make_string("u1");
  finalize["timeout_ms"] = JsonValue::make_number(3000);
  if (!send_request(fd, finalize) || !await_response(fd, 1000, response)) return 1;

  JsonObject stats = base_request("asr.stats", 1001);
  if (!send_request(fd, stats) || !await_response(fd, 1001, response)) return 1;
  const auto partials = response.find("partial_count");
  const auto finals = response.find("final_count");
  if (partials != response.end() && finals != response.end()) {
    std::printf("STATS   partial=%lld final=%lld\n", static_cast<long long>(partials->second.number),
                static_cast<long long>(finals->second.number));
  }

  JsonObject close = base_request("asr.close", 1002);
  if (!send_request(fd, close) || !await_response(fd, 1002, response)) return 1;
  ::close(fd);
  return 0;
}
