#include "frame_ring.h"

#include <cstring>
#include <new>

namespace diis::audio {

std::size_t FrameRing::required_bytes(std::size_t capacity) {
  return sizeof(RingControl) + capacity * sizeof(FrameSlot);
}

void FrameRing::init_region(void* region, std::size_t capacity) {
  new (region) RingControl();
  auto* slots = reinterpret_cast<FrameSlot*>(static_cast<std::byte*>(region) + sizeof(RingControl));
  for (std::size_t i = 0; i < capacity; ++i) new (&slots[i]) FrameSlot();
}

FrameRing::FrameRing(void* region, std::size_t capacity)
    : ctrl_(static_cast<RingControl*>(region)),
      slots_(reinterpret_cast<FrameSlot*>(static_cast<std::byte*>(region) + sizeof(RingControl))),
      capacity_(capacity) {}

bool FrameRing::push(const FrameHeader& header, const void* data, std::size_t len) {
  if (len > kMaxPayloadBytes) return false;

  const std::uint64_t pos = ctrl_->write_pos.load(std::memory_order_relaxed);
  const std::uint64_t read = ctrl_->read_pos.load(std::memory_order_acquire);
  if (pos - read >= capacity_) {
    // Drop oldest and account for it; the consumer observes the gap through
    // sequence numbers and marks discontinuity on the next frame it pops.
    ctrl_->read_pos.store(read + 1, std::memory_order_release);
    ctrl_->dropped.fetch_add(1, std::memory_order_relaxed);
  }

  FrameSlot& slot = slots_[pos & (capacity_ - 1)];
  slot.seq.store(2 * pos + 1, std::memory_order_release);  // writing
  FrameHeader stored = header;
  stored.payload_bytes = static_cast<std::uint32_t>(len);
  slot.header = stored;
  if (len != 0) std::memcpy(slot.payload, data, len);
  slot.seq.store(2 * pos + 2, std::memory_order_release);  // stable
  ctrl_->write_pos.store(pos + 1, std::memory_order_release);
  return true;
}

bool FrameRing::pop(FrameHeader& header, void* out, std::size_t out_cap, std::size_t& len) {
  for (int attempt = 0; attempt < 1024; ++attempt) {
    const std::uint64_t pos = ctrl_->read_pos.load(std::memory_order_relaxed);
    const std::uint64_t write = ctrl_->write_pos.load(std::memory_order_acquire);
    if (pos == write) return false;

    FrameSlot& slot = slots_[pos & (capacity_ - 1)];
    const std::uint64_t expected = 2 * pos + 2;
    const std::uint64_t s1 = slot.seq.load(std::memory_order_acquire);
    if (s1 < expected) continue;  // producer has not finished publishing
    if (s1 > expected) {
      // Slot was overwritten by the producer's drop-oldest; skip it.
      std::uint64_t expected_pos = pos;
      ctrl_->read_pos.compare_exchange_strong(expected_pos, pos + 1,
                                              std::memory_order_release,
                                              std::memory_order_relaxed);
      continue;
    }

    FrameHeader copy = slot.header;
    if (copy.payload_bytes > out_cap) return false;
    std::memcpy(out, slot.payload, copy.payload_bytes);
    if (slot.seq.load(std::memory_order_acquire) != s1) continue;  // torn read

    header = copy;
    len = copy.payload_bytes;
    ctrl_->read_pos.store(pos + 1, std::memory_order_release);
    return true;
  }
  return false;
}

std::uint64_t FrameRing::size() const {
  const std::uint64_t write = ctrl_->write_pos.load(std::memory_order_acquire);
  const std::uint64_t read = ctrl_->read_pos.load(std::memory_order_acquire);
  return write - read;
}

std::uint64_t FrameRing::dropped() const {
  return ctrl_->dropped.load(std::memory_order_relaxed);
}

}  // namespace diis::audio
