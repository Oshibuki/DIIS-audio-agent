#pragma once

#include <cstddef>
#include <cstdint>

namespace diis::audio {

enum class AudioFormat : std::uint16_t { S16LE = 0, F32LE = 1 };

// Upper bound of one frame payload; the ring refuses anything larger.
constexpr std::size_t kMaxPayloadBytes = 8192;

// Descriptor carried by the control plane / data plane. PCM lives in the
// payload, never in JSON (docs/03, ADR-008).
struct FrameHeader {
  std::uint64_t generation = 0;
  std::uint64_t sequence = 0;
  std::uint64_t start_sample = 0;
  std::uint64_t end_sample = 0;  // exclusive
  std::uint64_t monotonic_timestamp_ns = 0;
  std::uint32_t sample_rate = 0;
  std::uint16_t channels = 0;
  AudioFormat format = AudioFormat::S16LE;
  bool discontinuity = false;
  std::uint32_t payload_bytes = 0;
};

}  // namespace diis::audio
