#include "service.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <memory>
#include <string>

#include "connection.h"
#include "fake_engine.h"
#include "uds.h"
#ifdef DIIS_ASR_HAS_SHERPA
#include "sherpa_engine.h"
#endif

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

std::unique_ptr<IAsrEngine> make_engine(const std::string& kind, std::string& error) {
  if (kind == "fake") return std::make_unique<FakeAsrEngine>();
  if (kind == "sherpa") {
#ifdef DIIS_ASR_HAS_SHERPA
    return std::make_unique<SherpaOnlineEngine>();
#else
    error = "engine 'sherpa' not built (rebuild with -DDIIS_BUILD_SHERPA_ASR=ON)";
    return nullptr;
#endif
  }
  error = "unknown engine kind: " + kind;
  return nullptr;
}

}  // namespace

int run_service(const ServiceOptions& options) {
  if (options.socket_path.empty()) {
    std::fprintf(stderr, "diis-asr-service: --socket is required\n");
    return 2;
  }
  std::string error;
  auto engine = make_engine(options.engine_kind, error);
  if (!engine) {
    std::fprintf(stderr, "diis-asr-service: %s\n", error.c_str());
    return 2;
  }
  if (!engine->init(options.engine)) {
    std::fprintf(stderr, "diis-asr-service: engine '%s' init failed: %s\n", options.engine_kind.c_str(),
                 engine->last_error().c_str());
    return 2;
  }

  diis::ipc::UnixControlServer server;
  if (!server.listen(options.socket_path, error, 0700)) {
    std::fprintf(stderr, "diis-asr-service: listen failed: %s\n", error.c_str());
    return 1;
  }
  if (!parent_dir_private(options.socket_path, error)) {
    std::fprintf(stderr, "diis-asr-service: %s\n", error.c_str());
    server.close();
    return 1;
  }
  std::fprintf(stderr, "ENGINE %s num_threads=%d endpoint=%d model_dir=%s\n",
               options.engine_kind.c_str(), options.engine.num_threads,
               options.engine.enable_endpoint ? 1 : 0, options.engine.model_dir.c_str());
  std::fflush(stderr);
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
    serve_connection(fd, engine.get());
    ::close(fd);
  }
  return 0;
}

}  // namespace diis::asr
