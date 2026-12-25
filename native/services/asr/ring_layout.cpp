#include "ring_layout.h"

#include <cstddef>

#include "frame_ring.h"

namespace diis::asr {

namespace {

template <typename T, typename F>
std::size_t member_offset(F T::*member) {
  return reinterpret_cast<std::size_t>(&(reinterpret_cast<T*>(0)->*member));
}

}  // namespace

RingLayout current_ring_layout() {
  using diis::audio::FrameHeader;
  using diis::audio::FrameSlot;
  using diis::audio::RingControl;

  RingLayout layout{};
  layout.ctrl_size = sizeof(RingControl);
  layout.slot_bytes = sizeof(FrameSlot);
  layout.seq_offset = member_offset(&FrameSlot::seq);
  layout.generation_offset = member_offset(&FrameSlot::header) + member_offset(&FrameHeader::generation);
  layout.frame_sequence_offset = member_offset(&FrameSlot::header) + member_offset(&FrameHeader::sequence);
  layout.start_sample_offset = member_offset(&FrameSlot::header) + member_offset(&FrameHeader::start_sample);
  layout.end_sample_offset = member_offset(&FrameSlot::header) + member_offset(&FrameHeader::end_sample);
  layout.monotonic_timestamp_ns_offset =
      member_offset(&FrameSlot::header) + member_offset(&FrameHeader::monotonic_timestamp_ns);
  layout.sample_rate_offset = member_offset(&FrameSlot::header) + member_offset(&FrameHeader::sample_rate);
  layout.channels_offset = member_offset(&FrameSlot::header) + member_offset(&FrameHeader::channels);
  layout.format_offset = member_offset(&FrameSlot::header) + member_offset(&FrameHeader::format);
  layout.discontinuity_offset = member_offset(&FrameSlot::header) + member_offset(&FrameHeader::discontinuity);
  layout.payload_bytes_offset = member_offset(&FrameSlot::header) + member_offset(&FrameHeader::payload_bytes);
  layout.payload_offset = member_offset(&FrameSlot::payload);
  layout.write_pos_offset = member_offset(&RingControl::write_pos);
  layout.read_pos_offset = member_offset(&RingControl::read_pos);
  layout.dropped_offset = member_offset(&RingControl::dropped);
  return layout;
}

void write_ring_layout(const RingLayout& layout, diis::ipc::JsonObject& out) {
  using diis::ipc::JsonValue;
  out["ctrl_size"] = JsonValue::make_number(static_cast<double>(layout.ctrl_size));
  out["slot_bytes"] = JsonValue::make_number(static_cast<double>(layout.slot_bytes));
  out["seq_offset"] = JsonValue::make_number(static_cast<double>(layout.seq_offset));
  out["h_generation"] = JsonValue::make_number(static_cast<double>(layout.generation_offset));
  out["h_sequence"] = JsonValue::make_number(static_cast<double>(layout.frame_sequence_offset));
  out["h_start_sample"] = JsonValue::make_number(static_cast<double>(layout.start_sample_offset));
  out["h_end_sample"] = JsonValue::make_number(static_cast<double>(layout.end_sample_offset));
  out["h_monotonic_timestamp_ns"] =
      JsonValue::make_number(static_cast<double>(layout.monotonic_timestamp_ns_offset));
  out["h_sample_rate"] = JsonValue::make_number(static_cast<double>(layout.sample_rate_offset));
  out["h_channels"] = JsonValue::make_number(static_cast<double>(layout.channels_offset));
  out["h_format"] = JsonValue::make_number(static_cast<double>(layout.format_offset));
  out["h_discontinuity"] = JsonValue::make_number(static_cast<double>(layout.discontinuity_offset));
  out["h_payload_bytes"] = JsonValue::make_number(static_cast<double>(layout.payload_bytes_offset));
  out["p_payload"] = JsonValue::make_number(static_cast<double>(layout.payload_offset));
  out["ctrl_write_pos"] = JsonValue::make_number(static_cast<double>(layout.write_pos_offset));
  out["ctrl_read_pos"] = JsonValue::make_number(static_cast<double>(layout.read_pos_offset));
  out["ctrl_dropped"] = JsonValue::make_number(static_cast<double>(layout.dropped_offset));
}

}  // namespace diis::asr
