#pragma once

#include "engine.h"

namespace diis::asr {

// Serves one accepted control socket until the peer closes or sends asr.close.
void serve_connection(int fd, IAsrEngine* engine);

}  // namespace diis::asr
