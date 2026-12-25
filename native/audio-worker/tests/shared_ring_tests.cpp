#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdint>
#include <cstring>

#include "fd_pass.h"
#include "shared_ring.h"
#include "test_framework.h"

using namespace diis::audio;

TEST(shared_ring_fd_passes_and_frame_is_read_across_processes) {
  int sv[2];
  CHECK_EQ(::socketpair(AF_UNIX, SOCK_STREAM, 0, sv), 0);

  const pid_t pid = ::fork();
  CHECK(pid >= 0);

  if (pid == 0) {
    ::close(sv[1]);
    const int fd = diis::ipc::recv_fd(sv[0]);
    if (fd < 0) ::_exit(10);
    SharedRing ring = attach_shared_ring(fd, 8);
    if (ring.region == nullptr) ::_exit(11);

    FrameRing frames(ring.region, ring.capacity);
    FrameHeader header{};
    std::uint8_t payload[64];
    std::size_t len = 0;
    if (!frames.pop(header, payload, sizeof(payload), len)) ::_exit(12);

    const bool ok = header.sequence == 7 && header.generation == 2 && len == 4 &&
                    payload[0] == 0x11 && payload[3] == 0x44;
    unmap_shared_ring(ring, true);
    ::_exit(ok ? 0 : 13);
  }

  ::close(sv[0]);
  SharedRing ring = create_shared_ring(8);
  CHECK(ring.fd >= 0);
  CHECK(ring.region != nullptr);

  FrameRing frames(ring.region, ring.capacity);
  FrameHeader header{};
  header.generation = 2;
  header.sequence = 7;
  header.start_sample = 7 * 480;
  header.end_sample = header.start_sample + 480;
  const std::uint8_t payload[4] = {0x11, 0x22, 0x33, 0x44};
  CHECK(frames.push(header, payload, sizeof(payload)));

  CHECK(diis::ipc::send_fd(sv[1], ring.fd));
  ::close(sv[1]);

  int status = 0;
  CHECK(::waitpid(pid, &status, 0) == pid);
  CHECK(WIFEXITED(status));
  CHECK_EQ(WEXITSTATUS(status), 0);
  unmap_shared_ring(ring, true);
}

int main() { return diis::test::run_all(); }
