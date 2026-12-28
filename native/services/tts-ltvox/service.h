#pragma once

#include <string>

#include "engine.h"

namespace diis::tts {

struct ServiceOptions {
  std::string socket_path;
  // "fake" (default, CI/sandbox) or "ltvox" (requires DIIS_BUILD_LTVOX_TTS=ON).
  std::string engine_kind = "fake";
  std::string voice_id = "ltvox-01";
  int style = 1;
  TtsEngineConfig engine{};
};

int run_service(const ServiceOptions& options);

}  // namespace diis::tts
