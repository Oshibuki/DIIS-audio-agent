#pragma once

#include <cstddef>

#include "json_lite.h"

namespace diis::asr {

// Byte offsets of FrameRing/FrameSlot/FrameHeader. Advertised on the control
// plane so a non-C++ producer (the Node client) can write the same memfd layout
// without hard-coding a compiler ABI.
struct RingLayout {
  std::size_t ctrl_size;
  std::size_t slot_bytes;
  std::size_t seq_offset;
  std::size_t generation_offset;
  std::size_t frame_sequence_offset;
  std::size_t start_sample_offset;
  std::size_t end_sample_offset;
  std::size_t monotonic_timestamp_ns_offset;
  std::size_t sample_rate_offset;
  std::size_t channels_offset;
  std::size_t format_offset;
  std::size_t discontinuity_offset;
  std::size_t payload_bytes_offset;
  std::size_t payload_offset;
  std::size_t write_pos_offset;
  std::size_t read_pos_offset;
  std::size_t dropped_offset;
};

RingLayout current_ring_layout();
void write_ring_layout(const RingLayout& layout, diis::ipc::JsonObject& out);

}  // namespace diis::asr
