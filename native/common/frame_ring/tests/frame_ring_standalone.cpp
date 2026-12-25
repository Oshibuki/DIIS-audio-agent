// Verifies the frame ring works as a standalone shared module: this target
// links ONLY diis_frame_ring, so any accidental dependency on the audio-worker
// device/playback layer would break the build here.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>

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

struct Ring {
  explicit Ring(std::size_t capacity)
      : region(FrameRing::required_bytes(capacity)), ring(region.get(), capacity) {
    FrameRing::init_region(region.get(), capacity);
  }
  AlignedRegion region;
  FrameRing ring;
};

FrameHeader header_for(std::uint64_t sequence) {
  FrameHeader h;
  h.generation = 7;
  h.sequence = sequence;
  h.start_sample = sequence * 480;
  h.end_sample = h.start_sample + 480;
  h.monotonic_timestamp_ns = sequence * 10'000'000ULL;
  h.sample_rate = 48000;
  h.channels = 2;
  h.format = AudioFormat::S16LE;
  return h;
}

}  // namespace

TEST(frame_ring_required_bytes_scales_with_capacity) {
  const std::size_t two = FrameRing::required_bytes(2);
  const std::size_t eight = FrameRing::required_bytes(8);
  CHECK(eight > two);
  CHECK(two >= sizeof(RingControl));
  CHECK_EQ(eight - two, 6 * sizeof(FrameSlot));
}

TEST(frame_ring_roundtrip_preserves_header_and_payload) {
  Ring r(8);
  CHECK_EQ(r.ring.size(), 0u);

  std::uint8_t payload[16];
  for (std::size_t i = 0; i < sizeof(payload); ++i) payload[i] = static_cast<std::uint8_t>(i);
  CHECK(r.ring.push(header_for(3), payload, sizeof(payload)));
  CHECK_EQ(r.ring.size(), 1u);

  FrameHeader out{};
  std::uint8_t got[64] = {};
  std::size_t len = 0;
  CHECK(r.ring.pop(out, got, sizeof(got), len));
  CHECK_EQ(len, sizeof(payload));
  CHECK_EQ(out.sequence, 3u);
  CHECK_EQ(out.generation, 7u);
  CHECK_EQ(out.start_sample, 1440u);
  CHECK_EQ(out.payload_bytes, static_cast<std::uint32_t>(sizeof(payload)));
  CHECK(std::memcmp(got, payload, len) == 0);
  CHECK_EQ(r.ring.size(), 0u);

  FrameHeader none{};
  std::size_t none_len = 0;
  CHECK(!r.ring.pop(none, got, sizeof(got), none_len));
}

TEST(frame_ring_drop_oldest_is_counted_and_observable) {
  Ring r(2);
  std::uint8_t a = 1, b = 2, c = 3;
  CHECK(r.ring.push(header_for(0), &a, 1));
  CHECK(r.ring.push(header_for(1), &b, 1));
  CHECK(r.ring.push(header_for(2), &c, 1));
  CHECK_EQ(r.ring.dropped(), 1u);
  CHECK_EQ(r.ring.size(), 2u);

  FrameHeader out{};
  std::uint8_t got = 0;
  std::size_t len = 0;
  CHECK(r.ring.pop(out, &got, 1, len));
  CHECK_EQ(out.sequence, 1u);
  CHECK_EQ(got, 2);
  CHECK(r.ring.pop(out, &got, 1, len));
  CHECK_EQ(out.sequence, 2u);
}

TEST(frame_ring_rejects_oversized_payload) {
  Ring r(4);
  static std::uint8_t big[kMaxPayloadBytes + 1] = {};
  CHECK(!r.ring.push(header_for(0), big, sizeof(big)));
  CHECK_EQ(r.ring.size(), 0u);
}

int main() { return diis::test::run_all(); }
