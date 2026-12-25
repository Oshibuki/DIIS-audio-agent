#include "capture_pipeline.h"

namespace diis::audio {

CapturePipeline::CapturePipeline(IDeviceBackend& backend, FrameRing& ring)
    : backend_(backend), ring_(ring) {}

bool CapturePipeline::open() { return backend_.open(); }

bool CapturePipeline::pump_once() {
  FrameHeader header{};
  std::size_t len = 0;
  if (!backend_.read_frame(header, payload_, sizeof(payload_), len)) return false;
  return ring_.push(header, payload_, len);
}

bool CapturePipeline::pop(FrameHeader& header, void* out, std::size_t out_cap,
                          std::size_t& len) {
  if (!ring_.pop(header, out, out_cap, len)) return false;
  // Drops can happen before the first pop (consumer blocked from the start),
  // so compare the ring's drop counter as well as the sequence continuity.
  const std::uint64_t dropped_now = ring_.dropped();
  if ((have_last_ && (header.generation != last_generation_ ||
                      header.sequence != last_sequence_ + 1)) ||
      dropped_now > last_dropped_) {
    header.discontinuity = true;
  }
  last_dropped_ = dropped_now;
  have_last_ = true;
  last_generation_ = header.generation;
  last_sequence_ = header.sequence;
  return true;
}

}  // namespace diis::audio
