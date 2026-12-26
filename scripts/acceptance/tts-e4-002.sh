#!/usr/bin/env bash
# TEST-TTS-002 (E4, issue #64 / P5-V9): real LtVox engine + harness live
# playback staging-buffer run. Phases: fast-single (natural >=1x realtime
# feed), fast-burst (multi-segment queued back-to-back, supply outruns
# playback), slow-paced (controlled <1x realtime feed injection, default
# pace 0.5). Hard gates every phase: peak_staged_frames <= 200 (2.0 s
# logical waterline), ring_dropped == 0; underrun_frames == 0 gates the fast
# phases only — the slow phase records underruns honestly (DEC-P5-004).
# Usage: scripts/acceptance/tts-e4-002.sh [--out-dir DIR] [--pace 0.5]
# Smoke runs pass --out-dir build/... (never the evidence dir).
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/tts-e4-preflight.sh"

OUT="evidence/tts/raw/p5-v9-e4"
PACE=0.5
EXTRA=()
while [ $# -gt 0 ]; do
  case "$1" in
    --out-dir) OUT="$2"; shift 2;;
    --pace) PACE="$2"; shift 2;;
    *) EXTRA+=("$1"); shift;;
  esac
done
mkdir -p "$OUT"

e4_preflight "$OUT" >/dev/null
cp "$OUT/preflight.txt" "$OUT/preflight-002.txt"
md="$(e4_model_dir)"
SINK="$(pactl get-default-sink)"   # runtime query; node.name, never a numeric id
echo "target sink node.name: $SINK"
e4_snapshot_route "$OUT" route-before-002
e4_install_route_trap "$OUT" route-before-002

DRIVER_RC=0
node --experimental-strip-types scripts/acceptance/tts-e4-driver.ts \
  --test 002 --out-dir "$OUT" \
  --service-bin "$SERVICE_BIN" --harness-bin "$HARNESS_BIN" \
  --model-dir "$md" --node "$SINK" --pace "$PACE" \
  ${EXTRA[@]+"${EXTRA[@]}"} | tee "$OUT/EV-TTS-005-driver.stdout.log" || DRIVER_RC=1
[ "${PIPESTATUS[0]}" = "0" ] || DRIVER_RC="${PIPESTATUS[0]}"

.venv/bin/python scripts/acceptance/tts-e4-stats.py --test 002 \
  --driver-json "$OUT/EV-TTS-005-driver.json" --out "$OUT/EV-TTS-005-verdict.json" \
  --driver-rc "$DRIVER_RC"
echo "TEST-TTS-002 run complete; artifacts under $OUT"
