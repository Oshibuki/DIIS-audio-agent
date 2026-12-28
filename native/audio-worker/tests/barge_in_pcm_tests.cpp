// DEC-P6-010: raw s16le 48 kHz mono PCM playback source for the barge-in
// harness (TTS real-synthesis playback material). E3 model tests: mono→stereo
// frame geometry, sample-continuous EOF looping, and malformed input refusal.
#include <cstdint>
#include <string>
#include <vector>

#include "barge_in_pcm.h"
#include "constants.h"
#include "test_framework.h"

using namespace diis::audio;
using namespace diis::audio::harness;

namespace {

std::int16_t read_s16(const std::uint8_t* p) {
  return static_cast<std::int16_t>(static_cast<std::uint16_t>(
      static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8)));
}

}  // namespace

TEST(decode_rejects_empty_and_odd_byte_pcm) {
  std::vector<std::int16_t> out;
  std::string err;
  CHECK(!decode_s16le_mono(nullptr, 0, out, &err));
  CHECK_EQ(err, std::string("PCM input is empty"));
  const std::uint8_t one[1] = {0x01};
  CHECK(!decode_s16le_mono(one, 1, out, &err));
  CHECK(err.find("even") != std::string::npos);
}

TEST(pcm_frames_duplicate_mono_to_stereo_and_loop_sample_continuously) {
  std::vector<std::int16_t> samples(600);
  for (std::size_t i = 0; i < samples.size(); ++i) samples[i] = static_cast<std::int16_t>(i - 100);
  PcmFrameSource src;
  std::string err;
  CHECK(src.open_samples(samples, &err));
  std::vector<std::uint8_t> frame(kFramePayloadBytes);
  CHECK(src.next_frame(frame.data(), frame.size(), &err));
  for (std::size_t i = 0; i < kFrameSamples; ++i) {
    CHECK_EQ(read_s16(&frame[i * 4]), static_cast<std::int16_t>(static_cast<int>(i) - 100));
    CHECK_EQ(read_s16(&frame[i * 4 + 2]), read_s16(&frame[i * 4]));
  }
  CHECK(!src.looped());
  CHECK(src.next_frame(frame.data(), frame.size(), &err));
  CHECK(src.looped());
  // Samples 480..599 then wrap to samples 0..359: no zero insertion at EOF.
  for (std::size_t i = 0; i < 120; ++i) {
    CHECK_EQ(read_s16(&frame[i * 4]), static_cast<std::int16_t>(static_cast<int>(480 + i) - 100));
  }
  for (std::size_t i = 120; i < kFrameSamples; ++i) {
    CHECK_EQ(read_s16(&frame[i * 4]), static_cast<std::int16_t>(static_cast<int>(i - 120) - 100));
  }
  CHECK_EQ(src.frames_emitted(), 2ULL);
  CHECK_EQ(src.sample_count(), 600ULL);
}

TEST(non_48k_geometry_is_not_supported_by_frame_size_check) {
  std::vector<std::int16_t> samples(10, 1);
  PcmFrameSource src;
  std::string err;
  CHECK(src.open_samples(std::move(samples), &err));
  std::vector<std::uint8_t> small(4);
  CHECK(!src.next_frame(small.data(), small.size(), &err));
  CHECK(err.find("size mismatch") != std::string::npos);
}

int main() { return diis::test::run_all(); }
