#pragma once

#include <cstddef>
#include <memory>
#include <new>

#include "frame_ring.h"

namespace diis::audio {

// In-process backing storage. Unlike a byte vector, the allocation must satisfy
// the same over-alignment as the control block and every slot in a mapped ring.
class FrameRingRegion {
 public:
  explicit FrameRingRegion(std::size_t capacity)
      : storage_(::operator new(FrameRing::required_bytes(capacity), kAlignment)) {
    FrameRing::init_region(data(), capacity);
  }

  void* data() const { return storage_.get(); }

 private:
  static_assert(alignof(RingControl) >= alignof(FrameSlot));
  static constexpr std::align_val_t kAlignment{alignof(RingControl)};

  struct Deleter {
    void operator()(void* ptr) const noexcept { ::operator delete(ptr, kAlignment); }
  };
  std::unique_ptr<void, Deleter> storage_;
};

}  // namespace diis::audio
