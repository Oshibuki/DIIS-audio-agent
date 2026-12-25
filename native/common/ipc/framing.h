#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace diis::ipc {

// 4-byte big-endian length prefix + UTF-8 JSON body. Must stay byte-identical
// to src/ipc/framing.ts (ADR-008, docs/17).
constexpr std::size_t kMaxFrameBytes = 1048576;

std::vector<std::uint8_t> encode_frame(const std::string& json);

class FrameDecoder {
 public:
  std::vector<std::string> push(const std::uint8_t* data, std::size_t len);
  std::size_t buffered_bytes() const { return buffer_.size(); }

 private:
  std::vector<std::uint8_t> buffer_;
};

}  // namespace diis::ipc
