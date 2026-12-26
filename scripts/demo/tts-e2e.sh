#!/usr/bin/env bash
# One-command E3 demo (issue #56): fake TTS engine inside a real
# diis-tts-ltvox-service subprocess; the TS client (src/tts/) speaks one
# final=true segment and prints the streamed audio→segment_done event
# sequence pulled from the UDS control plane + memfd data plane. No LtVox
# sources, no model weights, no PipeWire.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root"

cmake -S native -B build/native -G Ninja -DDIIS_BUILD_MODEL_SERVICES=ON >/dev/null
cmake --build build/native --target diis-tts-ltvox-service >/dev/null

work="$(mktemp -d)"
cleanup() {
  rm -rf "$work"
}
trap cleanup EXIT INT TERM

# The provider spawns its own per-session child and reclaims it (SIGTERM→1s→
# SIGKILL, temp dir removed); the demo writes the streamed PCM under $work.
node --experimental-strip-types examples/tts-demo.ts "$work/tts-demo.pcm"
