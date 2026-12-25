#include "uds.h"

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "framing.h"

namespace diis::ipc {
namespace {

bool ensure_parent_dir(const std::string& socket_path, std::string& error) {
  const auto slash = socket_path.find_last_of('/');
  if (slash == std::string::npos || slash == 0) return true;
  const std::string dir = socket_path.substr(0, slash);
  if (::mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) {
    error = std::string("mkdir failed: ") + std::strerror(errno);
    return false;
  }
  return true;
}

}  // namespace

UnixControlServer::~UnixControlServer() { close(); }

void UnixControlServer::close() {
  if (listen_fd_ >= 0) {
    ::close(listen_fd_);
    listen_fd_ = -1;
  }
  if (!path_.empty()) {
    ::unlink(path_.c_str());
    path_.clear();
  }
}

bool UnixControlServer::listen(const std::string& socket_path, std::string& error, mode_t socket_mode) {
  close();
  if (!ensure_parent_dir(socket_path, error)) return false;
  ::unlink(socket_path.c_str());

  const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) {
    error = std::string("socket failed: ") + std::strerror(errno);
    return false;
  }

  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  if (socket_path.size() >= sizeof(addr.sun_path)) {
    error = "socket path too long";
    ::close(fd);
    return false;
  }
  std::strncpy(addr.sun_path, socket_path.c_str(), sizeof(addr.sun_path) - 1);

  if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    error = std::string("bind failed: ") + std::strerror(errno);
    ::close(fd);
    return false;
  }
  ::chmod(socket_path.c_str(), socket_mode);
  if (::listen(fd, 4) != 0) {
    error = std::string("listen failed: ") + std::strerror(errno);
    ::close(fd);
    return false;
  }
  listen_fd_ = fd;
  path_ = socket_path;
  return true;
}

int UnixControlServer::accept_peer(uid_t& peer_uid, gid_t& peer_gid, std::string& error) {
  if (listen_fd_ < 0) {
    error = "not listening";
    return -1;
  }
  const int fd = ::accept(listen_fd_, nullptr, nullptr);
  if (fd < 0) {
    error = std::string("accept failed: ") + std::strerror(errno);
    return -1;
  }
  ucred cred{};
  socklen_t len = sizeof(cred);
  if (::getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) != 0) {
    error = std::string("SO_PEERCRED failed: ") + std::strerror(errno);
    ::close(fd);
    return -1;
  }
  if (cred.uid != ::getuid()) {
    error = "peer uid mismatch";
    ::close(fd);
    return -1;
  }
  peer_uid = cred.uid;
  peer_gid = cred.gid;
  return fd;
}

bool send_frame(int fd, const std::string& json) {
  std::vector<std::uint8_t> frame;
  try {
    frame = encode_frame(json);
  } catch (...) {
    return false;
  }
  std::size_t offset = 0;
  while (offset < frame.size()) {
    const ssize_t n = ::write(fd, frame.data() + offset, frame.size() - offset);
    if (n <= 0) {
      if (n < 0 && errno == EINTR) continue;
      return false;
    }
    offset += static_cast<std::size_t>(n);
  }
  return true;
}

bool recv_frame(int fd, std::string& json) {
  std::uint8_t header[4];
  std::size_t got = 0;
  while (got < 4) {
    const ssize_t n = ::read(fd, header + got, 4 - got);
    if (n <= 0) {
      if (n < 0 && errno == EINTR) continue;
      return false;
    }
    got += static_cast<std::size_t>(n);
  }
  const std::uint32_t length = (static_cast<std::uint32_t>(header[0]) << 24) |
                               (static_cast<std::uint32_t>(header[1]) << 16) |
                               (static_cast<std::uint32_t>(header[2]) << 8) |
                               static_cast<std::uint32_t>(header[3]);
  if (length == 0 || length > kMaxFrameBytes) return false;

  std::string body(length, '\0');
  std::size_t offset = 0;
  while (offset < length) {
    const ssize_t n = ::read(fd, body.data() + offset, length - offset);
    if (n <= 0) {
      if (n < 0 && errno == EINTR) continue;
      return false;
    }
    offset += static_cast<std::size_t>(n);
  }
  json = std::move(body);
  return true;
}

}  // namespace diis::ipc
