#pragma once

#include <cstdint>
#include <functional>

#include "device_backend.h"

namespace diis::audio {

// Deterministic device backend for CI. Frames carry monotonic sequence and
// sample cursors; the clock is injectable so tests never sleep.
class FakeDeviceBackend : public IDeviceBackend {
 public:
  using Clock = std::function<std::uint64_t()>;

  explicit FakeDeviceBackend(Clock clock = nullptr);

  bool open() override;
  void close() override;
  DeviceState state() const override { return state_; }
  bool read_frame(FrameHeader& header, void* payload, std::size_t cap,
                  std::size_t& len) override;

  std::uint64_t generation() const { return generation_; }

 private:
  Clock clock_;
  DeviceState state_ = DeviceState::Closed;
  std::uint64_t generation_ = 0;
  std::uint64_t sequence_ = 0;
  std::uint64_t sample_cursor_ = 0;
};

}  // namespace diis::audio
