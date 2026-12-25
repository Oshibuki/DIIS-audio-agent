#pragma once

#include <string>

#include "engine.h"

namespace diis::asr {

struct ServiceOptions {
  std::string socket_path;
  EngineConfig engine{};
};

int run_service(const ServiceOptions& options);

}  // namespace diis::asr
