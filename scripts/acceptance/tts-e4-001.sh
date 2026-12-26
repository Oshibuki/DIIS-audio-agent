#!/usr/bin/env bash
# TEST-TTS-001 (E4, issue #63 / P5-V8): real LtVox engine + real src/tts client
# per-segment Chinese speak -> event stream -> harness live playback; collects
# first_audio_ms samples (N>=20) and computes p50/p95 against the frozen
# threshold (p95 <= 1.0 s, DEC-P5-005; freeze recorded before scoring).
# Usage: scripts/acceptance/tts-e4-001.sh [--out-dir DIR] [--n N]
# Smoke runs pass --out-dir build/... (never the evidence dir).
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/tts-e4-preflight.sh"

OUT="evidence/tts/raw/p5-v8-e4"
N=30
EXTRA=()
while [ $# -gt 0 ]; do
  case "$1" in
    --out-dir) OUT="$2"; shift 2;;
    --n) N="$2"; shift 2;;
    *) EXTRA+=("$1"); shift;;
  esac
done
mkdir -p "$OUT"

e4_preflight "$OUT" >/dev/null
cp "$OUT/preflight.txt" "$OUT/preflight-001.txt"
e4_snapshot_route "$OUT" route-before
e4_install_route_trap "$OUT"

e4_run_driver "$OUT" EV-TTS-003 001 scripts/acceptance/tts-e4-driver.ts \
  --freeze-json "$OUT/threshold-freeze.json" \
  -- --test 001 --n "$N" ${EXTRA[@]+"${EXTRA[@]}"}
echo "TEST-TTS-001 run complete; artifacts under $OUT"
