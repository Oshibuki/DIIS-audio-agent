#!/usr/bin/env bash
# TEST-TTS-007 (E4, issue #65 / P5-V10): dual independent-OS-process LtVox
# sessions switch at a segment boundary through ONE playback output. Session A
# (ltvox-01) plays while session B (ltvox-02) is submitted; the harness bumps
# playback_generation on B's first frame, old-generation frames are discarded
# at the sink (zero output after the switch) and late A chunks are rejected at
# the seam. Verdict computes old/new output-interval sample overlap from the
# per-frame pw_stream ledger (must be 0) and checks the cancel/kill -9 injection
# rounds for zero process/tmp leakage. Profile V discipline comes from the
# shared preflight library (route snapshot + trap, runtime-queried node.name).
# Usage: scripts/acceptance/tts-e4-007.sh [--out-dir DIR]
# Smoke runs pass --out-dir build/... (never the evidence dir).
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/tts-e4-preflight.sh"

OUT="evidence/tts/raw/p5-v10-e4"
EXTRA=()
while [ $# -gt 0 ]; do
  case "$1" in
    --out-dir) OUT="$2"; shift 2;;
    *) EXTRA+=("$1"); shift;;
  esac
done
mkdir -p "$OUT"

e4_preflight "$OUT" >/dev/null
cp "$OUT/preflight.txt" "$OUT/preflight-007.txt"
md="$(e4_model_dir)"
SINK="$(pactl get-default-sink)"   # runtime query; node.name, never a numeric id
echo "target sink node.name: $SINK"
e4_snapshot_route "$OUT" route-before-007
e4_install_route_trap "$OUT" route-before-007

pgrep -af "diis-tts-ltvox-service" > "$OUT/pids-before-007.txt" 2>/dev/null || echo "(no service procs)" > "$OUT/pids-before-007.txt"

DRIVER_RC=0
node --experimental-strip-types scripts/acceptance/tts-e4-007-driver.ts \
  --out-dir "$OUT" \
  --service-bin "$SERVICE_BIN" --harness-bin "$HARNESS_BIN" \
  --model-dir "$md" --node "$SINK" \
  --voice-a ltvox-01 --voice-b ltvox-02 \
  ${EXTRA[@]+"${EXTRA[@]}"} | tee "$OUT/EV-TTS-007-driver.stdout.log" || DRIVER_RC=1
[ "${PIPESTATUS[0]}" = "0" ] || DRIVER_RC="${PIPESTATUS[0]}"

pgrep -af "diis-tts-ltvox-service" > "$OUT/pids-after-007.txt" 2>/dev/null || echo "(no service procs)" > "$OUT/pids-after-007.txt"
# Explanatory record for the RK-13 constraint: the engine's mutable state
# symbols live in the service binary's per-process data segment (process-local
# globals; multi-instance in one process would share them), which is why every
# session owns one OS process.
nm build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service 2>/dev/null \
  | awk '$2 ~ /^[bBdD]$/ {print}' | head -40 > "$OUT/service-globals-007-nm.txt" || true

.venv/bin/python scripts/acceptance/tts-e4-007-stats.py --test 007 \
  --driver-json "$OUT/EV-TTS-007-driver.json" --out "$OUT/EV-TTS-007-verdict.json" \
  --driver-rc "$DRIVER_RC"
echo "TEST-TTS-007 run complete; artifacts under $OUT"
