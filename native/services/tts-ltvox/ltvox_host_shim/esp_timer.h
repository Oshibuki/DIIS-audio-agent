// Host-portable stand-in for the ESP-IDF esp_timer API used by the pinned
// LtVox upstream (main/engine/stream8.cpp includes "esp_timer.h" only under
// CH8_C3_STAGED). DIIS builds the engine sources on Linux hosts, so this shim
// provides the single symbol the upstream references. Implementation lives in
// ltvox_bridge.cpp (std::chrono::steady_clock microseconds, monotonic).
// Apache-2.0 upstream: ltvox-esp32c3, pinned commit 811d669b07eebcf96c9ad2b72fa022823eeef1c5.
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Microseconds since an unspecified monotonic origin, matching
// esp_timer_get_time()'s contract closely enough for engine timing stats.
int64_t esp_timer_get_time(void);

#ifdef __cplusplus
}
#endif
