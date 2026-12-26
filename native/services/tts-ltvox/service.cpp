#include "service.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <memory>
#include <string>

#include "connection.h"
#include "fake_engine.h"
#include "uds.h"

namespace diis::tts {
namespace {

// Same hard gate as diis-asr-service: the socket's parent directory must be
// owner-only, otherwise a foreign socket path could be swapped under us.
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

std::unique_ptr<ITtsEngine> make_engine(const std::string& kind, std::string& error) {
  if (kind == "fake") return std::make_unique<FakeTtsEngine>();
  if (kind == "ltvox") {
    // The LtVoxEngine TU and its build gate (DIIS_BUILD_LTVOX_TTS +
    // LTVOX_UPSTREAM_DIR pin check) belong to the real-engine slice (#60).
#ifdef DIIS_TTS_HAS_LTVOX
    return make_ltvox_engine();
#else
    error = "engine 'ltvox' not built (rebuild with -DDIIS_BUILD_LTVOX_TTS=ON "
            "-DLTVOX_UPSTREAM_DIR=<pinned checkout>)";
    return nullptr;
#endif
  }
  error = "unknown engine kind: " + kind;
  return nullptr;
}

}  // namespace

int run_service(const ServiceOptions& options) {
  if (options.socket_path.empty()) {
    std::fprintf(stderr, "diis-tts-ltvox-service: --socket is required\n");
    return 2;
  }
  std::string error;
  auto engine = make_engine(options.engine_kind, error);
  if (!engine) {
    std::fprintf(stderr, "diis-tts-ltvox-service: %s\n", error.c_str());
    return 2;
  }
  TtsEngineConfig config = options.engine;
  config.style = options.style;
  config.default_voice = voice_number(options.voice_id);
  if (!engine->init(config)) {
    std::fprintf(stderr, "diis-tts-ltvox-service: engine '%s' init failed: %s\n",
                 options.engine_kind.c_str(), engine->last_error().c_str());
    return 2;
  }

  diis::ipc::UnixControlServer server;
  if (!server.listen(options.socket_path, error, 0700)) {
    std::fprintf(stderr, "diis-tts-ltvox-service: listen failed: %s\n", error.c_str());
    return 1;
  }
  if (!parent_dir_private(options.socket_path, error)) {
    std::fprintf(stderr, "diis-tts-ltvox-service: %s\n", error.c_str());
    server.close();
    return 1;
  }
  std::fprintf(stderr, "ENGINE %s voice=%s style=%d\n", options.engine_kind.c_str(),
               options.voice_id.c_str(), options.style);
  std::fflush(stderr);
  std::printf("LISTENING %s\n", options.socket_path.c_str());
  std::fflush(stdout);

  for (;;) {
    uid_t uid = 0;
    gid_t gid = 0;
    const int fd = server.accept_peer(uid, gid, error);
    if (fd < 0) {
      if (error == "not listening") break;
      std::fprintf(stderr, "diis-tts-ltvox-service: accept failed: %s\n", error.c_str());
      continue;
    }
    // One connection at a time; P5 keeps one session per process (docs/20
    // §进程与拓扑), so the data plane stays strictly single-producer.
    serve_connection(fd, engine.get());
    ::close(fd);
  }
  return 0;
}

}  // namespace diis::tts
