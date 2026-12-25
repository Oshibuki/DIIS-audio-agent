#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>

#include "capture_pipeline.h"
#include "constants.h"
#include "fake_device_backend.h"
#include "frame_ring.h"
#include "test_framework.h"

using namespace diis::audio;

namespace {

class AlignedRegion {
 public:
  explicit AlignedRegion(std::size_t bytes)
      : ptr_(::operator new(bytes, std::align_val_t(64))), bytes_(bytes) {
    std::memset(ptr_, 0, bytes_);
  }
  ~AlignedRegion() { ::operator delete(ptr_, std::align_val_t(64)); }
  AlignedRegion(const AlignedRegion&) = delete;
  AlignedRegion& operator=(const AlignedRegion&) = delete;

  void* get() const { return ptr_; }

 private:
  void* ptr_;
  std::size_t bytes_;
};

FrameHeader make_header(std::uint64_t sequence) {
  FrameHeader h{};
  h.generation = 0;
  h.sequence = sequence;
  h.start_sample = sequence * kFrameSamples;
  h.end_sample = h.start_sample + kFrameSamples;
  h.monotonic_timestamp_ns = 1000 + sequence;
  h.sample_rate = static_cast<std::uint32_t>(kSampleRate);
  h.channels = static_cast<std::uint16_t>(kChannels);
  h.format = AudioFormat::S16LE;
  return h;
}

}  // namespace

TEST(constants_cover_required_windows) {
  CHECK(kCaptureRingFrames >= frames_for_seconds(kCaptureRingSeconds));
  CHECK(kPlaybackRingFrames >= frames_for_seconds(kPlaybackStagingSeconds));
  CHECK((kCaptureRingFrames & (kCaptureRingFrames - 1)) == 0);
  CHECK((kPlaybackRingFrames & (kPlaybackRingFrames - 1)) == 0);
}

TEST(ring_roundtrips_one_frame) {
  constexpr std::size_t kCapacity = 8;
  AlignedRegion region(FrameRing::required_bytes(kCapacity));
  FrameRing::init_region(region.get(), kCapacity);
  FrameRing ring(region.get(), kCapacity);

  FrameHeader in = make_header(3);
  std::uint8_t payload[kFramePayloadBytes];
  std::memset(payload, 0xAB, sizeof(payload));
  CHECK(ring.push(in, payload, sizeof(payload)));

  FrameHeader out{};
  std::uint8_t readback[kFramePayloadBytes];
  std::size_t len = 0;
  CHECK(ring.pop(out, readback, sizeof(readback), len));
  CHECK_EQ(len, sizeof(payload));
  CHECK_EQ(out.sequence, in.sequence);
  CHECK_EQ(out.start_sample, in.start_sample);
  CHECK_EQ(out.end_sample, in.end_sample);
  CHECK_EQ(out.monotonic_timestamp_ns, in.monotonic_timestamp_ns);
  CHECK_EQ(static_cast<int>(out.format), static_cast<int>(AudioFormat::S16LE));
  CHECK(readback[0] == 0xAB && readback[sizeof(readback) - 1] == 0xAB);
  CHECK_EQ(ring.size(), std::uint64_t{0});
}

TEST(ring_is_bounded_and_drops_oldest) {
  constexpr std::size_t kCapacity = 4;
  AlignedRegion region(FrameRing::required_bytes(kCapacity));
  FrameRing::init_region(region.get(), kCapacity);
  FrameRing ring(region.get(), kCapacity);

  std::uint8_t payload[16] = {};
  for (std::uint64_t i = 0; i < 6; ++i) {
    CHECK(ring.push(make_header(i), payload, sizeof(payload)));
  }
  CHECK_EQ(ring.size(), std::uint64_t{kCapacity});
  CHECK_EQ(ring.dropped(), std::uint64_t{2});

  FrameHeader out{};
  std::uint8_t readback[16];
  std::size_t len = 0;
  CHECK(ring.pop(out, readback, sizeof(readback), len));
  CHECK_EQ(out.sequence, std::uint64_t{2});
}

TEST(fake_backend_produces_expected_frame) {
  FakeDeviceBackend backend([] { return std::uint64_t{12345}; });
  CHECK_EQ(static_cast<int>(backend.state()), static_cast<int>(DeviceState::Closed));
  CHECK(backend.open());
  CHECK_EQ(static_cast<int>(backend.state()), static_cast<int>(DeviceState::Capturing));

  FrameHeader header{};
  std::uint8_t payload[kFramePayloadBytes];
  std::size_t len = 0;
  CHECK(backend.read_frame(header, payload, sizeof(payload), len));
  CHECK_EQ(header.generation, std::uint64_t{0});
  CHECK_EQ(header.sequence, std::uint64_t{0});
  CHECK_EQ(header.start_sample, std::uint64_t{0});
  CHECK_EQ(header.end_sample, std::uint64_t{kFrameSamples});
  CHECK_EQ(header.monotonic_timestamp_ns, std::uint64_t{12345});
  CHECK_EQ(header.sample_rate, std::uint32_t{kSampleRate});
  CHECK_EQ(header.channels, std::uint16_t{kChannels});
  CHECK_EQ(len, kFramePayloadBytes);
}

TEST(pipeline_pumps_and_pops_without_gap) {
  constexpr std::size_t kCapacity = 8;
  AlignedRegion region(FrameRing::required_bytes(kCapacity));
  FrameRing::init_region(region.get(), kCapacity);
  FrameRing ring(region.get(), kCapacity);
  FakeDeviceBackend backend([] { return std::uint64_t{1}; });
  CapturePipeline pipeline(backend, ring);

  CHECK(pipeline.open());
  CHECK(pipeline.pump_once());

  FrameHeader out{};
  std::uint8_t readback[kFramePayloadBytes];
  std::size_t len = 0;
  CHECK(pipeline.pop(out, readback, sizeof(readback), len));
  CHECK_EQ(out.sequence, std::uint64_t{0});
  CHECK(!out.discontinuity);
}

TEST(pipeline_marks_discontinuity_after_drop) {
  constexpr std::size_t kCapacity = 4;
  AlignedRegion region(FrameRing::required_bytes(kCapacity));
  FrameRing::init_region(region.get(), kCapacity);
  FrameRing ring(region.get(), kCapacity);
  FakeDeviceBackend backend([] { return std::uint64_t{1}; });
  CapturePipeline pipeline(backend, ring);

  CHECK(pipeline.open());
  CHECK(pipeline.pump_once());

  FrameHeader out{};
  std::uint8_t readback[kFramePayloadBytes];
  std::size_t len = 0;
  CHECK(pipeline.pop(out, readback, sizeof(readback), len));
  CHECK_EQ(out.sequence, std::uint64_t{0});

  for (int i = 0; i < 10; ++i) CHECK(pipeline.pump_once());
  CHECK(ring.dropped() > 0);

  CHECK(pipeline.pop(out, readback, sizeof(readback), len));
  CHECK(out.sequence > 1);
  CHECK(out.discontinuity);
}

int main() { return diis::test::run_all(); }
