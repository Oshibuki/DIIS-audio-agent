#include "service.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <string>

#include "connection.h"
#include "fake_engine.h"
#include "uds.h"

namespace diis::asr {
namespace {

bool parent_dir_private(const std::string& socket_path, std::string& error) {
  const auto slash = socket_path.find_last_of('/');
  const std::string dir =
      slash == std::string::npos ? "." : (slash == 0 ? "/" : socket_path.substr(0, slash));
  struct stat info {};
  if (::stat(dir.c_str(), &info) != 0) {
    error = "stat socket parent failed: " + dir;
    return false;
  }
  if ((info.st_mode & 0077) != 0) {
    error = "socket parent dir must be 0700: " + dir;
    return false;
  }
  return true;
}

}  // namespace

int run_service(const ServiceOptions& options) {
  if (options.socket_path.empty()) {
    std::fprintf(stderr, "diis-asr-service: --socket is required\n");
    return 2;
  }
  FakeAsrEngine engine;
  if (!engine.init(options.engine)) {
    std::fprintf(stderr, "diis-asr-service: invalid engine config\n");
    return 2;
  }

  diis::ipc::UnixControlServer server;
  std::string error;
  if (!server.listen(options.socket_path, error, 0700)) {
    std::fprintf(stderr, "diis-asr-service: listen failed: %s\n", error.c_str());
    return 1;
  }
  if (!parent_dir_private(options.socket_path, error)) {
    std::fprintf(stderr, "diis-asr-service: %s\n", error.c_str());
    server.close();
    return 1;
  }
  std::printf("LISTENING %s\n", options.socket_path.c_str());
  std::fflush(stdout);

  for (;;) {
    uid_t uid = 0;
    gid_t gid = 0;
    const int fd = server.accept_peer(uid, gid, error);
    if (fd < 0) {
      if (error == "not listening") break;
      std::fprintf(stderr, "diis-asr-service: accept failed: %s\n", error.c_str());
      continue;
    }
    serve_connection(fd, &engine);
    ::close(fd);
  }
  return 0;
}

}  // namespace diis::asr
