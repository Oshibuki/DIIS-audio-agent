#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>

#include "capture_pipeline.h"
#include "fake_device_backend.h"
#include "shared_ring.h"
#include "test_framework.h"

using namespace diis::audio;

namespace {

long read_pss_kb() {
  std::ifstream rollup("/proc/self/smaps_rollup");
  std::string key;
  while (rollup >> key) {
    if (key == "Pss:") {
      long value = -1;
      rollup >> value;
      return value;
    }
  }
  return -1;
}

void push_range(FrameRing& ring, std::uint64_t from, std::uint64_t to) {
  for (std::uint64_t seq = from; seq < to; ++seq) {
    FrameHeader header{};
    header.generation = 1;
    header.sequence = seq;
    header.start_sample = seq * kFrameSamples;
    header.end_sample = header.start_sample + kFrameSamples;
    const std::uint8_t pcm[2] = {0, 0};
    CHECK(ring.push(header, pcm, sizeof(pcm)));
  }
}

}  // namespace

// TEST-AUD-003 (E3): a consumer blocked for 3 s of 10 ms frames resumes and the
// next frame is marked; every later gap is marked again.
TEST(aud003_every_gap_is_marked) {
  SharedRing shared = create_shared_ring(8);
  CHECK(shared.region != nullptr);
  FrameRing ring(shared.region, shared.capacity);
  FakeDeviceBackend backend;
  CapturePipeline pipeline(backend, ring);

  push_range(ring, 0, 300);  // 3 s blocked -> drop-oldest
  CHECK_EQ(ring.dropped(), std::uint64_t{292});
  CHECK_EQ(ring.size(), std::uint64_t{8});
  std::printf("TEST-AUD-003 blocked=300 frames dropped=%llu retained=%llu\n",
              static_cast<unsigned long long>(ring.dropped()),
              static_cast<unsigned long long>(ring.size()));

  FrameHeader header{};
  std::uint8_t out[8];
  std::size_t len = 0;
  CHECK(pipeline.pop(header, out, sizeof(out), len));
  CHECK(header.discontinuity);
  const std::uint64_t after_gap = header.sequence;

  CHECK(pipeline.pop(header, out, sizeof(out), len));
  CHECK(!header.discontinuity);
  CHECK_EQ(header.sequence, after_gap + 1);

  push_range(ring, 300, 320);  // second overflow
  CHECK(ring.dropped() > 292);
  bool marked = false;
  while (pipeline.pop(header, out, sizeof(out), len)) {
    if (header.discontinuity) {
      marked = true;
      break;
    }
  }
  CHECK(marked);
}

// TEST-AUD-006 (E3): producer faster than consumer stays bounded and the ring
// costs no more than 5 MB of PSS.
TEST(aud006_bounded_queue_and_pss_budget) {
  const long before = read_pss_kb();
  CHECK(before >= 0);

  SharedRing shared = create_shared_ring(kCaptureRingFrames);
  CHECK(shared.region != nullptr);
  FrameRing ring(shared.region, shared.capacity);

  push_range(ring, 0, kCaptureRingFrames * 3);
  CHECK(ring.size() <= ring.capacity());
  CHECK_EQ(ring.size(), static_cast<std::uint64_t>(ring.capacity()));
  CHECK(ring.dropped() > 0);

  const long after = read_pss_kb();
  CHECK(after >= 0);
  CHECK(after - before <= 5 * 1024);
  std::printf("TEST-AUD-006 capacity=%zu dropped=%llu pss_delta_kb=%ld (limit 5120)\n",
              ring.capacity(), static_cast<unsigned long long>(ring.dropped()), after - before);
}

int main() { return diis::test::run_all(); }
