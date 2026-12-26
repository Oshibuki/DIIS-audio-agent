#!/usr/bin/env bash
# TEST-TTS-006 (E4, issue #63 / P5-V8): 24k and 48k negotiation + service-exit
# resampling + live PipeWire playback, each vs the same-text 16k baseline
# (engine determinism probe included). Duration error <= 1% (docs/11), no
# speed change (envelope/ASR content + duration ratio), noise listening
# record (manual review slot when user volume ~2% caps audible checks).
# Usage: scripts/acceptance/tts-e4-006.sh [--out-dir DIR] [--text-id tts-base-012]
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/tts-e4-preflight.sh"

OUT="evidence/tts/raw/p5-v8-e4"
TEXT_ID=tts-base-012
while [ $# -gt 0 ]; do
  case "$1" in
    --out-dir) OUT="$2"; shift 2;;
    --text-id) TEXT_ID="$2"; shift 2;;
    *) echo "unknown arg $1" >&2; exit 2;;
  esac
done
mkdir -p "$OUT"

e4_preflight "$OUT" >/dev/null
md="$(e4_model_dir)"
SINK="$(pactl get-default-sink)"   # runtime query; node.name, never a numeric id
echo "target sink node.name: $SINK"
e4_snapshot_route "$OUT" route-before-006
e4_install_route_trap "$OUT" route-before-006

TEXT="$({ command -v jq >/dev/null && jq -r --arg id "$TEXT_ID" '.items[]|select(.id==$id).text' evidence/tts/corpus/tts-eval-corpus.json; } 2>/dev/null \
  || .venv/bin/python -c "import json,sys;d=json.load(open('evidence/tts/corpus/tts-eval-corpus.json'));print(next(i['text'] for i in d['items'] if i['id']=='$TEXT_ID'))")"
[ -n "$TEXT" ] || { echo "corpus text $TEXT_ID not found" >&2; exit 2; }

DRIVER_RC=0
node --experimental-strip-types scripts/acceptance/tts-e4-driver.ts \
  --test 006 --out-dir "$OUT" \
  --service-bin "$SERVICE_BIN" --harness-bin "$HARNESS_BIN" \
  --model-dir "$md" --node "$SINK" --text006 "$TEXT" \
  | tee "$OUT/EV-TTS-004-driver.stdout.log" || DRIVER_RC=1
[ "${PIPESTATUS[0]}" = "0" ] || DRIVER_RC="${PIPESTATUS[0]}"

.venv/bin/python scripts/acceptance/tts-e4-stats.py --test 006 \
  --driver-json "$OUT/EV-TTS-004-driver.json" --out "$OUT/EV-TTS-004-verdict.json" \
  --text-id "$TEXT_ID" --driver-rc "$DRIVER_RC"
echo "TEST-TTS-006 run complete; artifacts under $OUT"
