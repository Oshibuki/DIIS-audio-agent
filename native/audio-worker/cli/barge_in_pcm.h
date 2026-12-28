#pragma once

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "constants.h"

namespace diis::audio::harness {

// Raw s16le 48 kHz mono PCM reader for the barge-in harness playback material
// (DEC-P6-010: TTS real-synthesis playback side). Samples are duplicated to
// the 48 kHz / 2 ch / s16le 10 ms frame geometry used by PlaybackSinkCore;
// EOF loops back to sample 0 so a continuous session can play indefinitely.
// No audio sample is invented: every output sample comes from the input PCM.

inline bool decode_s16le_mono(const std::uint8_t* bytes, std::size_t byte_count,
                              std::vector<std::int16_t>& out, std::string* error) {
  if (byte_count == 0) {
    if (error != nullptr) *error = "PCM input is empty";
    return false;
  }
  if (byte_count % 2 != 0) {
    if (error != nullptr) *error = "raw s16le PCM must have an even byte count";
    return false;
  }
  out.resize(byte_count / 2);
  for (std::size_t i = 0; i < out.size(); ++i) {
    const std::uint16_t lo = bytes[2 * i];
    const std::uint16_t hi = bytes[2 * i + 1];
    out[i] = static_cast<std::int16_t>(static_cast<std::uint16_t>((hi << 8) | lo));
  }
  return true;
}

inline bool read_pcm_file(const std::string& path, std::vector<std::int16_t>& samples,
                          std::string* error) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    if (error != nullptr) *error = "cannot open PCM file: " + path;
    return false;
  }
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg();
  in.seekg(0, std::ios::beg);
  if (size <= 0) {
    if (error != nullptr) *error = "PCM file is empty: " + path;
    return false;
  }
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
  in.read(reinterpret_cast<char*>(bytes.data()), size);
  if (in.gcount() != size) {
    if (error != nullptr) *error = "short read on PCM file: " + path;
    return false;
  }
  return decode_s16le_mono(bytes.data(), bytes.size(), samples, error);
}

inline bool read_pcm_stdin(std::vector<std::int16_t>& samples, std::string* error) {
  std::vector<std::uint8_t> bytes;
  std::uint8_t chunk[65536];
  for (;;) {
    const std::size_t n = std::fread(chunk, 1, sizeof(chunk), stdin);
    if (n == 0) break;
    bytes.insert(bytes.end(), chunk, chunk + n);
  }
  if (std::ferror(stdin)) {
    if (error != nullptr) *error = "error reading PCM from stdin";
    return false;
  }
  return decode_s16le_mono(bytes.data(), bytes.size(), samples, error);
}

class PcmFrameSource {
 public:
  bool open_samples(std::vector<std::int16_t> samples, std::string* error) {
    if (samples.empty()) {
      if (error != nullptr) *error = "PCM input is empty";
      return false;
    }
    samples_ = std::move(samples);
    pos_ = 0;
    frames_emitted_ = 0;
    looped_ = false;
    return true;
  }

  bool open_path(const std::string& path, std::string* error) {
    std::vector<std::int16_t> samples;
    if (!read_pcm_file(path, samples, error)) return false;
    return open_samples(std::move(samples), error);
  }

  std::size_t sample_count() const { return samples_.size(); }
  std::uint64_t frames_emitted() const { return frames_emitted_; }
  bool looped() const { return looped_; }

  // Fill one interleaved 48 kHz / 2 ch / s16le 10 ms frame.
  bool next_frame(std::uint8_t* dst, std::size_t bytes, std::string* error) {
    constexpr std::size_t kSamples = diis::audio::kFrameSamples;
    if (bytes != kSamples * 4) {
      if (error != nullptr) *error = "PCM frame buffer size mismatch";
      return false;
    }
    if (samples_.empty()) {
      if (error != nullptr) *error = "PCM input is empty";
      return false;
    }
    for (std::size_t i = 0; i < kSamples; ++i) {
      if (pos_ >= samples_.size()) {
        pos_ = 0;
        looped_ = true;
      }
      const std::uint16_t bits = static_cast<std::uint16_t>(samples_[pos_++]);
      const std::uint8_t lo = static_cast<std::uint8_t>(bits & 0xff);
      const std::uint8_t hi = static_cast<std::uint8_t>((bits >> 8) & 0xff);
      const std::size_t off = i * 4;
      dst[off] = lo;
      dst[off + 1] = hi;
      dst[off + 2] = lo;
      dst[off + 3] = hi;
    }
    ++frames_emitted_;
    return true;
  }

 private:
  std::vector<std::int16_t> samples_;
  std::size_t pos_ = 0;
  std::uint64_t frames_emitted_ = 0;
  bool looped_ = false;
};

}  // namespace diis::audio::harness
