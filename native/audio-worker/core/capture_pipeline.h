#pragma once

#include <cstddef>
#include <cstdint>

#include "constants.h"
#include "device_backend.h"
#include "frame_ring.h"

namespace diis::audio {

// Wires a device backend into the bounded ring and marks discontinuity on the
// first frame after a gap (dropped frames, generation change or device loss).
class CapturePipeline {
 public:
  CapturePipeline(IDeviceBackend& backend, FrameRing& ring);

  bool open();
  bool pump_once();
  bool pop(FrameHeader& header, void* out, std::size_t out_cap, std::size_t& len);

  std::uint64_t dropped() const { return ring_.dropped(); }

 private:
  IDeviceBackend& backend_;
  FrameRing& ring_;
  std::uint8_t payload_[kMaxPayloadBytes]{};
  bool have_last_ = false;
  std::uint64_t last_generation_ = 0;
  std::uint64_t last_sequence_ = 0;
  std::uint64_t last_dropped_ = 0;
};

}  // namespace diis::audio
