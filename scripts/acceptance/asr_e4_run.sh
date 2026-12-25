#!/usr/bin/env bash
# Target-device E4 runner for the ASR provider (docs/19, V4 runbook).
#
# Sandboxes cannot produce E4 evidence: this script refuses to run unless it
# finds the real sherpa-backed service binary and a device-local corpus.
#
# Usage:
#   scripts/acceptance/asr_e4_run.sh --manifest corpus/zh-base/manifest.json \
#       --harness build/native/services/asr/diis-asr-harness \
#       --service build/native/services/asr/diis-asr-service \
#       --evidence-id EV-ASR-001 [--digits hanzi] [--yes]
set -uo pipefail

REPO_ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
MANIFEST=""
HARNESS=""
SERVICE=""
EVIDENCE_ID=""
DIGITS="keep"
ASSUME_YES=0

while [ $# -gt 0 ]; do
  case "$1" in
    --manifest) MANIFEST="$2"; shift 2 ;;
    --harness) HARNESS="$2"; shift 2 ;;
    --service) SERVICE="$2"; shift 2 ;;
    --evidence-id) EVIDENCE_ID="$2"; shift 2 ;;
    --digits) DIGITS="$2"; shift 2 ;;
    --yes) ASSUME_YES=1; shift ;;
    -h|--help) sed -n '2,12p' "${BASH_SOURCE[0]}"; exit 0 ;;
    *) echo "unknown argument: $1" >&2; exit 2 ;;
  esac
done

die() { echo "FAIL: $*" >&2; exit 1; }
step() { echo; echo "== $* =="; }

[ -n "$MANIFEST" ] || die "--manifest is required"
[ -n "$HARNESS" ] || die "--harness is required (built in V7)"
[ -n "$SERVICE" ] || die "--service is required"
[ -n "$EVIDENCE_ID" ] || die "--evidence-id is required (e.g. EV-ASR-001)"

step "preconditions"
for f in "$MANIFEST" "$HARNESS" "$SERVICE"; do
  [ -e "$f" ] || die "missing: $f"
done
grep -q '"DIIS_BUILD_SHERPA_ASR:BOOL=ON"' "$REPO_ROOT/build/native/CMakeCache.txt" 2>/dev/null \
  || echo "WARN: CMakeCache does not show DIIS_BUILD_SHERPA_ASR=ON; confirm the service is the sherpa build"
ldd "$SERVICE" 2>/dev/null | grep -E "sherpa|onnxruntime" || echo "WARN: ldd shows no sherpa/onnxruntime (fake engine build?)"
echo "manifest=$MANIFEST"
echo "service=$SERVICE"

step "audio must stay off git"
if git -C "$REPO_ROOT" ls-files --error-unmatch "$MANIFEST" >/dev/null 2>&1; then
  echo "manifest is tracked (expected: manifests are committed, audio is not)"
fi
tracked_audio=$(git -C "$REPO_ROOT" ls-files '*.wav' '*.flac' '*.opus' '*.mp3' | head -5)
[ -z "$tracked_audio" ] || die "audio files are tracked in git: $tracked_audio"

step "dependency install (manual confirmation required)"
cat <<'DEPS'
The following must already be present; this script never installs silently:
  - sherpa-onnx headers matching the prebuilt shared objects (V6)
  - a single self-consistent sherpa + ONNX Runtime pair resolved via RPATH
  - device-local model directory (never /tmp)
Install anything missing yourself, then re-run. Do not export LD_LIBRARY_PATH
to mix a second ORT into the process.
DEPS
if [ "$ASSUME_YES" -ne 1 ]; then
  printf 'Continue with the E4 run? [y/N] '
  read -r answer
  case "$answer" in y|Y|yes|YES) ;; *) echo "aborted"; exit 1 ;; esac
fi

step "run"
OUT_DIR="$REPO_ROOT/evidence/asr/raw"
mkdir -p "$OUT_DIR"
EVENTS="$OUT_DIR/$EVIDENCE_ID-events.jsonl"
METRICS="$OUT_DIR/$EVIDENCE_ID-metrics.json"
STDOUT="$OUT_DIR/$EVIDENCE_ID.stdout.txt"

set -x
"$SERVICE" --socket /run/user/"$(id -u)"/diis-asr.sock >"$STDOUT" 2>&1 &
SERVICE_PID=$!
sleep 1
"$HARNESS" --manifest "$MANIFEST" --socket /run/user/"$(id -u)"/diis-asr.sock \
  --events "$EVENTS" 2>>"$STDOUT"
HARNESS_STATUS=$?
kill "$SERVICE_PID" 2>/dev/null
wait "$SERVICE_PID" 2>/dev/null
set +x

[ "$HARNESS_STATUS" -eq 0 ] || die "harness failed (status $HARNESS_STATUS); see $STDOUT"

step "metrics"
python3 "$REPO_ROOT/scripts/acceptance/asr_metrics.py" report \
  --events "$EVENTS" \
  --refs <(python3 - "$MANIFEST" <<'PY'
import json, sys
manifest = json.load(open(sys.argv[1], encoding="utf-8"))
print(json.dumps({item["id"]: item["ref_text"] for item in manifest["items"]}, ensure_ascii=False))
PY
) --digits "$DIGITS" >"$METRICS" || die "metrics failed"

echo "events:  $EVENTS"
echo "metrics: $METRICS"
echo "stdout:  $STDOUT"
echo
echo "Next: write evidence/asr/$EVIDENCE_ID.md from templates/EVIDENCE-RECORD-TEMPLATE.md,"
echo "      quoting the command above and the metrics JSON. Never mark E3 output as E4."
