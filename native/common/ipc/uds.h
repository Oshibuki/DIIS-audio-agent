#pragma once

#include <sys/types.h>

#include <string>

namespace diis::ipc {

// UDS control-plane server with SO_PEERCRED enforcement and owner-only socket
// permissions (ADR-008, ADR-011).
class UnixControlServer {
 public:
  ~UnixControlServer();

  bool listen(const std::string& socket_path, std::string& error);
  // Returns a connected fd only when the peer uid matches this process.
  int accept_peer(uid_t& peer_uid, gid_t& peer_gid, std::string& error);
  void close();

 private:
  int listen_fd_ = -1;
  std::string path_;
};

bool send_frame(int fd, const std::string& json);
bool recv_frame(int fd, std::string& json);

}  // namespace diis::ipc
