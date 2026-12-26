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
md="$(e4_model_dir)"
SINK="$(pactl get-default-sink)"   # runtime query; node.name, never a numeric id
echo "target sink node.name: $SINK"
e4_snapshot_route "$OUT" route-before
e4_install_route_trap "$OUT"

DRIVER_RC=0
node --experimental-strip-types scripts/acceptance/tts-e4-driver.ts \
  --test 001 --out-dir "$OUT" \
  --service-bin "$SERVICE_BIN" --harness-bin "$HARNESS_BIN" \
  --model-dir "$md" --node "$SINK" --n "$N" \
  ${EXTRA[@]+"${EXTRA[@]}"} | tee "$OUT/EV-TTS-003-driver.stdout.log" || DRIVER_RC=1
[ "${PIPESTATUS[0]}" = "0" ] || DRIVER_RC="${PIPESTATUS[0]}"

.venv/bin/python scripts/acceptance/tts-e4-stats.py --test 001 \
  --driver-json "$OUT/EV-TTS-003-driver.json" --out "$OUT/EV-TTS-003-verdict.json" \
  --freeze-json "$OUT/threshold-freeze.json" --driver-rc "$DRIVER_RC"
echo "TEST-TTS-001 run complete; artifacts under $OUT"
