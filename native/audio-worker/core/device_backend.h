#pragma once

#include <cstddef>

#include "audio_frame.h"

namespace diis::audio {

// AudioSource states (docs/05).
enum class DeviceState { Closed, Opening, Capturing, Recovering, Failed };

// The injection seam: the core never knows whether frames come from a real
// PipeWire node or the deterministic fake used by CI.
class IDeviceBackend {
 public:
  virtual ~IDeviceBackend() = default;

  virtual bool open() = 0;
  virtual void close() = 0;
  virtual DeviceState state() const = 0;

  // Fills one frame. Returns false when no frame is currently available.
  virtual bool read_frame(FrameHeader& header, void* payload, std::size_t cap,
                          std::size_t& len) = 0;
};

}  // namespace diis::audio
