#include <cstdint>

#include "constants.h"
#include "playback_controller.h"
#include "shared_ring.h"
#include "test_framework.h"

using namespace diis::audio;

namespace {

bool submit_one(PlaybackController& controller) {
  FrameHeader header{};
  const std::uint8_t pcm[2] = {0, 0};
  return controller.submit(header, pcm, sizeof(pcm));
}

}  // namespace

TEST(playback_staging_is_bounded_to_two_seconds) {
  SharedRing shared = create_shared_ring(kPlaybackRingFrames);
  CHECK(shared.region != nullptr);
  FrameRing staging(shared.region, shared.capacity);
  PlaybackController controller(staging);
  for (std::size_t i = 0; i < kPlaybackRingFrames * 2; ++i) CHECK(submit_one(controller));
  CHECK(staging.size() <= staging.capacity());
  CHECK_EQ(staging.size(), static_cast<std::uint64_t>(staging.capacity()));
}

TEST(explicit_stop_is_idempotent) {
  SharedRing shared = create_shared_ring(kPlaybackRingFrames);
  FrameRing staging(shared.region, shared.capacity);
  PlaybackController controller(staging);

  CHECK(controller.explicit_stop());
  CHECK(controller.explicit_stop());
  CHECK_EQ(controller.stop_requests(), std::uint64_t{2});
  CHECK_EQ(controller.stop_transitions(), std::uint64_t{1});
  CHECK(controller.stop_state() == StopState::StopAccepted);
}

TEST(no_new_data_is_submitted_after_stop) {
  SharedRing shared = create_shared_ring(kPlaybackRingFrames);
  FrameRing staging(shared.region, shared.capacity);
  PlaybackController controller(staging);

  CHECK(submit_one(controller));
  const std::uint64_t before = staging.size();
  CHECK(controller.explicit_stop());
  CHECK(!controller.can_submit());
  CHECK(!submit_one(controller));
  CHECK_EQ(staging.size(), before);
}

int main() { return diis::test::run_all(); }
