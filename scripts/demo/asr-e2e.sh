#!/usr/bin/env bash
# One-command E3 demo: fake ASR engine, real UDS control plane + memfd data
# plane, partial -> final text output. No sherpa, no model, no device.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root"

cmake -S native -B build/native -G Ninja -DDIIS_BUILD_MODEL_SERVICES=ON >/dev/null
cmake --build build/native --target diis-asr-service diis-asr-demo >/dev/null

work="$(mktemp -d)"
service_pid=""
cleanup() {
  if [[ -n "$service_pid" ]]; then
    kill "$service_pid" 2>/dev/null || true
    wait "$service_pid" 2>/dev/null || true
  fi
  rm -rf "$work"
}
trap cleanup EXIT INT TERM

socket="$work/asr.sock"
build/native/services/asr/diis-asr-service --socket "$socket" --partial-interval-samples 1600 \
  >"$work/service.log" 2>&1 &
service_pid=$!

for _ in $(seq 1 100); do
  if grep -q LISTENING "$work/service.log" 2>/dev/null; then
    break
  fi
  sleep 0.05
done
if ! grep -q LISTENING "$work/service.log" 2>/dev/null; then
  echo "diis-asr-service did not start:" >&2
  cat "$work/service.log" >&2
  exit 1
fi

build/native/services/asr/diis-asr-demo --socket "$socket" --frames 50
