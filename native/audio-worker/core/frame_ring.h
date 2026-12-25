#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "audio_frame.h"
#include "constants.h"

namespace diis::audio {

struct alignas(64) RingControl {
  std::atomic<std::uint64_t> write_pos{0};
  std::atomic<std::uint64_t> read_pos{0};
  std::atomic<std::uint64_t> dropped{0};
};

// One slot per frame. `seq` is a seqlock: odd while being written, even when
// stable, and derived from the absolute position so a consumer can detect an
// overwrite by the producer's drop-oldest policy.
struct alignas(64) FrameSlot {
  std::atomic<std::uint64_t> seq{0};
  FrameHeader header{};
  std::uint8_t payload[kMaxPayloadBytes];
};

// Bounded SPSC ring over a caller-provided memory region so the same layout can
// back both the in-process core ring (T1) and the memfd data plane (T3).
class FrameRing {
 public:
  static std::size_t required_bytes(std::size_t capacity);
  static void init_region(void* region, std::size_t capacity);

  FrameRing(void* region, std::size_t capacity);

  bool push(const FrameHeader& header, const void* data, std::size_t len);
  bool pop(FrameHeader& header, void* out, std::size_t out_cap, std::size_t& len);

  std::uint64_t size() const;
  std::uint64_t dropped() const;
  std::size_t capacity() const { return capacity_; }

 private:
  RingControl* ctrl_;
  FrameSlot* slots_;
  std::size_t capacity_;
};

}  // namespace diis::audio
