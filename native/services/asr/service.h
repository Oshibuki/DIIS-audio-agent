#pragma once

#include <string>

#include "engine.h"

namespace diis::asr {

struct ServiceOptions {
  std::string socket_path;
  // "fake" (default, CI/sandbox) or "sherpa" (requires DIIS_BUILD_SHERPA_ASR=ON).
  std::string engine_kind = "fake";
  EngineConfig engine{};
};

int run_service(const ServiceOptions& options);

}  // namespace diis::asr
