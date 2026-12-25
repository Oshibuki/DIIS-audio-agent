#include "framing.h"

#include <stdexcept>

namespace diis::ipc {

std::vector<std::uint8_t> encode_frame(const std::string& json) {
  if (json.empty() || json.size() > kMaxFrameBytes) {
    throw std::runtime_error("frame body length out of range");
  }
  std::vector<std::uint8_t> out(4 + json.size());
  const auto len = static_cast<std::uint32_t>(json.size());
  out[0] = static_cast<std::uint8_t>((len >> 24) & 0xff);
  out[1] = static_cast<std::uint8_t>((len >> 16) & 0xff);
  out[2] = static_cast<std::uint8_t>((len >> 8) & 0xff);
  out[3] = static_cast<std::uint8_t>(len & 0xff);
  for (std::size_t i = 0; i < json.size(); ++i) {
    out[4 + i] = static_cast<std::uint8_t>(json[i]);
  }
  return out;
}

std::vector<std::string> FrameDecoder::push(const std::uint8_t* data, std::size_t len) {
  buffer_.insert(buffer_.end(), data, data + len);
  std::vector<std::string> messages;
  std::size_t offset = 0;
  while (buffer_.size() - offset >= 4) {
    const std::uint32_t length = (static_cast<std::uint32_t>(buffer_[offset]) << 24) |
                                 (static_cast<std::uint32_t>(buffer_[offset + 1]) << 16) |
                                 (static_cast<std::uint32_t>(buffer_[offset + 2]) << 8) |
                                 static_cast<std::uint32_t>(buffer_[offset + 3]);
    if (length == 0 || length > kMaxFrameBytes) {
      throw std::runtime_error("invalid frame length");
    }
    if (buffer_.size() - offset - 4 < length) break;
    messages.emplace_back(reinterpret_cast<const char*>(buffer_.data() + offset + 4), length);
    offset += 4 + length;
  }
  if (offset != 0) buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(offset));
  return messages;
}

}  // namespace diis::ipc
