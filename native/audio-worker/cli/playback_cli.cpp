#include <cstdio>
#include <cstring>

#include "constants.h"
#include "playback_controller.h"
#include "shared_ring.h"

namespace {

int run(const char* command) {
  diis::audio::SharedRing shared = diis::audio::create_shared_ring(diis::audio::kPlaybackRingFrames);
  if (shared.region == nullptr) {
    std::fprintf(stderr, "failed to create playback staging\n");
    return 2;
  }
  diis::audio::FrameRing staging(shared.region, shared.capacity);
  diis::audio::PlaybackController controller(staging);

  if (std::strcmp(command, "explicit_stop") == 0) {
    controller.explicit_stop();
    std::printf(
        "{\"type\":\"playback.stop_accepted\",\"state\":\"stop_accepted\","
        "\"physical_silence\":false}\n");
    return 0;
  }
  if (std::strcmp(command, "stop_twice") == 0) {
    controller.explicit_stop();
    controller.explicit_stop();
    std::printf("{\"stop_requests\":%llu,\"stop_transitions\":%llu}\n",
                static_cast<unsigned long long>(controller.stop_requests()),
                static_cast<unsigned long long>(controller.stop_transitions()));
    return 0;
  }
  if (std::strcmp(command, "stop_then_submit") == 0) {
    controller.explicit_stop();
    diis::audio::FrameHeader header{};
    const std::uint8_t pcm[2] = {0, 0};
    const bool submitted = controller.submit(header, pcm, sizeof(pcm));
    std::printf("{\"submitted_after_stop\":%s}\n", submitted ? "true" : "false");
    return submitted ? 1 : 0;
  }
  std::fprintf(stderr, "usage: %s <explicit_stop|stop_twice|stop_then_submit>\n",
               "diis-playback-cli");
  return 2;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s <explicit_stop|stop_twice|stop_then_submit>\n", argv[0]);
    return 2;
  }
  return run(argv[1]);
}
