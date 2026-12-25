#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "device_backend.h"

namespace diis::audio {

// Configuration for the real PipeWire capture backend (T8a, ADR-018).
// Target is a stable PipeWire node.name (docs/17), never a numeric object id.
// For a null-sink virtual device `diis-aud004-vsink`, bind to its monitor
// source `diis-aud004-vsink.monitor` (Profile V per ADR-017).
struct PipeWireBackendConfig {
  std::string target_node_name;
  std::uint32_t sample_rate = 48000;
  std::uint16_t channels = 2;
  // Maximum frames buffered between the rt process callback and read_frame().
  std::size_t max_buffered_frames = 512;
};

// Real PipeWire device backend implementing the IDeviceBackend injection seam.
// - Binds to a stable node.name via PW_KEY_TARGET_OBJECT (format negotiated by
//   PipeWire to S16LE/2ch/48 kHz, matching core/constants.h geometry).
// - Watches the PipeWire registry for target-node removal/reappearance and
//   drives Recovering -> Capturing with a monotonically increasing generation.
// - Emits fixed 10 ms frames with monotonic sample cursor and marks
//   discontinuity on the first frame after a reconnect or buffer gap.
class PipeWireDeviceBackend : public IDeviceBackend {
 public:
  explicit PipeWireDeviceBackend(PipeWireBackendConfig config);
  ~PipeWireDeviceBackend() override;

  PipeWireDeviceBackend(const PipeWireDeviceBackend&) = delete;
  PipeWireDeviceBackend& operator=(const PipeWireDeviceBackend&) = delete;

  bool open() override;
  void close() override;
  DeviceState state() const override;
  bool read_frame(FrameHeader& header, void* payload, std::size_t cap,
                  std::size_t& len) override;

  // Diagnostics surfaced to the E4 evidence harness (TEST-AUD-001/002/004/005).
  std::uint64_t generation() const;
  std::uint64_t xrun_count() const;
  std::uint64_t reconnect_count() const;
  std::uint64_t frames_emitted() const;
  const std::string& target_node_name() const;

  struct Impl;

 private:
  std::unique_ptr<Impl> impl_;
};

}  // namespace diis::audio
