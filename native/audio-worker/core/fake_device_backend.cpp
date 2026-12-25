#include "fake_device_backend.h"

#include <chrono>
#include <cstring>

#include "constants.h"

namespace diis::audio {
namespace {

std::uint64_t steady_clock_ns() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

}  // namespace

FakeDeviceBackend::FakeDeviceBackend(Clock clock)
    : clock_(clock ? std::move(clock) : Clock(steady_clock_ns)) {}

bool FakeDeviceBackend::open() {
  if (state_ == DeviceState::Capturing) return true;
  state_ = DeviceState::Opening;
  sequence_ = 0;
  sample_cursor_ = 0;
  state_ = DeviceState::Capturing;
  return true;
}

void FakeDeviceBackend::close() { state_ = DeviceState::Closed; }

bool FakeDeviceBackend::read_frame(FrameHeader& header, void* payload, std::size_t cap,
                                   std::size_t& len) {
  if (state_ != DeviceState::Capturing) return false;
  const std::size_t bytes = kFramePayloadBytes;
  if (bytes > cap) return false;

  header = FrameHeader{};
  header.generation = generation_;
  header.sequence = sequence_;
  header.start_sample = sample_cursor_;
  header.end_sample = sample_cursor_ + kFrameSamples;
  header.monotonic_timestamp_ns = clock_();
  header.sample_rate = static_cast<std::uint32_t>(kSampleRate);
  header.channels = static_cast<std::uint16_t>(kChannels);
  header.format = AudioFormat::S16LE;
  header.discontinuity = false;

  // Deterministic payload pattern so tests can assert the bytes travelled.
  auto* out = static_cast<std::uint8_t*>(payload);
  std::memset(out, static_cast<int>(sequence_ & 0xff), bytes);
  len = bytes;

  ++sequence_;
  sample_cursor_ += kFrameSamples;
  return true;
}

}  // namespace diis::audio
