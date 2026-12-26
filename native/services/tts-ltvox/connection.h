#pragma once

#include "engine.h"

namespace diis::tts {

// Serves one accepted control socket until the peer closes or sends tts.close.
void serve_connection(int fd, ITtsEngine* engine);

}  // namespace diis::tts
