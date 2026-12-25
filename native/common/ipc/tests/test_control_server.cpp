#include <unistd.h>

#include <cstdio>
#include <string>

#include "handshake.h"
#include "uds.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s <socket-path>\n", argv[0]);
    return 2;
  }
  diis::ipc::UnixControlServer server;
  std::string error;
  if (!server.listen(argv[1], error)) {
    std::fprintf(stderr, "listen failed: %s\n", error.c_str());
    return 1;
  }
  std::printf("LISTENING\n");
  std::fflush(stdout);

  uid_t uid = 0;
  gid_t gid = 0;
  const int fd = server.accept_peer(uid, gid, error);
  if (fd < 0) {
    std::fprintf(stderr, "accept failed: %s\n", error.c_str());
    return 1;
  }
  std::string hello;
  if (diis::ipc::recv_frame(fd, hello)) {
    const auto ack = diis::ipc::negotiate_hello(hello);
    diis::ipc::send_frame(fd, diis::ipc::hello_ack_to_json(ack));
  }
  ::close(fd);
  return 0;
}
