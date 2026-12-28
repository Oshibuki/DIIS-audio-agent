#include "aec_reference_tap.h"

#include <cstring>

namespace diis::audio {

AecReferenceTap::AecReferenceTap(
    const std::atomic<std::uint64_t>& playback_generation,
    AecReferenceTapConfig config)
    : playback_generation_(playback_generation),
      capacity_(config.queue_capacity == 0 ? 1 : config.queue_capacity),
      enabled_(config.enabled),
      queue_(capacity_),
      last_generation_(playback_generation.load(std::memory_order_acquire)) {}

AecReferenceTap::~AecReferenceTap() { detach(); }

void AecReferenceTap::attach(PlaybackSinkCore& core) {
  if (attached_core_ == &core) {
    if (enabled_.load(std::memory_order_acquire)) {
      core.set_write_observer(this, &AecReferenceTap::write_thunk);
    }
    return;
  }
  detach();
  attached_core_ = &core;
  if (enabled_.load(std::memory_order_acquire)) {
    core.set_write_observer(this, &AecReferenceTap::write_thunk);
  }
}

void AecReferenceTap::detach() {
  if (attached_core_ != nullptr) {
    attached_core_->clear_write_observer();
    attached_core_ = nullptr;
  }
}

void AecReferenceTap::set_enabled(bool enabled) {
  if (enabled) {
    enabled_.store(true, std::memory_order_release);
    if (attached_core_ != nullptr) {
      attached_core_->set_write_observer(this, &AecReferenceTap::write_thunk);
    }
  } else {
    if (attached_core_ != nullptr) attached_core_->clear_write_observer();
    enabled_.store(false, std::memory_order_release);
  }
}

bool AecReferenceTap::enabled() const {
  return enabled_.load(std::memory_order_acquire);
}

std::uint64_t AecReferenceTap::reference_generation() const {
  return playback_generation_.load(std::memory_order_acquire);
}

bool AecReferenceTap::is_current_generation(std::uint64_t generation) const {
  return generation == reference_generation();
}

void AecReferenceTap::write_thunk(void* context, const FrameHeader& header,
                                  const std::uint8_t* pcm, std::size_t bytes,
                                  const PlaybackLedgerEntry& entry) {
  static_cast<AecReferenceTap*>(context)->handle_write(header, pcm, bytes, entry);
}

void AecReferenceTap::handle_write(const FrameHeader& header,
                                   const std::uint8_t* pcm, std::size_t bytes,
                                   const PlaybackLedgerEntry& entry) {
  // Tee off: one atomic load and return — no lock, no copy.
  if (!enabled_.load(std::memory_order_acquire)) return;
  if (entry.generation != playback_generation_.load(std::memory_order_acquire)) {
    stale_writeout_frames_.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  if (pcm == nullptr || bytes == 0 || bytes > kMaxPayloadBytes) return;

  std::lock_guard<std::mutex> lock(mu_);
  if (!enabled_.load(std::memory_order_acquire)) return;
  sync_generation_locked();
  if (entry.generation != last_generation_) {
    // Generation advanced between pop and write-out: reject the stale frame.
    stale_writeout_frames_.fetch_add(1, std::memory_order_relaxed);
    return;
  }

  if (count_ == capacity_) {
    head_ = (head_ + 1) % capacity_;
    --count_;
    overflow_frames_.fetch_add(1, std::memory_order_relaxed);
  }
  const std::size_t tail = (head_ + count_) % capacity_;
  ReferenceFrame& slot = queue_[tail];
  slot.header = header;
  // Ledger-row metadata is authoritative for reference alignment.
  slot.header.generation = entry.generation;
  slot.header.sequence = entry.sequence;
  slot.header.start_sample = entry.start_sample;
  slot.header.end_sample = entry.end_sample;
  slot.header.payload_bytes = static_cast<std::uint32_t>(bytes);
  slot.written_ns = entry.written_ns;
  std::memcpy(slot.pcm.data(), pcm, bytes);
  ++count_;
  copied_frames_.fetch_add(1, std::memory_order_relaxed);
}

bool AecReferenceTap::sync_generation() {
  std::lock_guard<std::mutex> lock(mu_);
  return sync_generation_locked();
}

bool AecReferenceTap::sync_generation_locked() {
  const std::uint64_t current = playback_generation_.load(std::memory_order_acquire);
  if (current == last_generation_) return false;
  const std::uint64_t previous = last_generation_;
  last_generation_ = current;
  generation_switches_.fetch_add(1, std::memory_order_relaxed);
  last_invalidated_generation_.store(previous, std::memory_order_release);

  // Reference frames are queued in write order with monotonic generations, so
  // purging old-generation frames from the head is exact.
  while (count_ > 0 && queue_[head_].header.generation != current) {
    head_ = (head_ + 1) % capacity_;
    --count_;
    invalidated_frames_.fetch_add(1, std::memory_order_relaxed);
  }
  return true;
}

bool AecReferenceTap::pop(ReferenceFrame& out) {
  std::lock_guard<std::mutex> lock(mu_);
  sync_generation_locked();
  if (count_ == 0) return false;
  const ReferenceFrame& slot = queue_[head_];
  out.header = slot.header;
  out.written_ns = slot.written_ns;
  std::memcpy(out.pcm.data(), slot.pcm.data(), slot.header.payload_bytes);
  head_ = (head_ + 1) % capacity_;
  --count_;
  return true;
}

std::size_t AecReferenceTap::purge_queued() {
  std::lock_guard<std::mutex> lock(mu_);
  const std::size_t dropped = count_;
  if (dropped > 0) {
    invalidated_frames_.fetch_add(dropped, std::memory_order_relaxed);
    head_ = 0;
    count_ = 0;
  }
  return dropped;
}

std::uint64_t AecReferenceTap::available() const {
  std::lock_guard<std::mutex> lock(mu_);
  return count_;
}

std::uint64_t AecReferenceTap::copied_frames() const {
  return copied_frames_.load(std::memory_order_relaxed);
}
std::uint64_t AecReferenceTap::overflow_frames() const {
  return overflow_frames_.load(std::memory_order_relaxed);
}
std::uint64_t AecReferenceTap::invalidated_frames() const {
  return invalidated_frames_.load(std::memory_order_relaxed);
}
std::uint64_t AecReferenceTap::stale_writeout_frames() const {
  return stale_writeout_frames_.load(std::memory_order_relaxed);
}
std::uint64_t AecReferenceTap::generation_switches() const {
  return generation_switches_.load(std::memory_order_relaxed);
}
std::uint64_t AecReferenceTap::last_invalidated_generation() const {
  return last_invalidated_generation_.load(std::memory_order_acquire);
}

}  // namespace diis::audio
