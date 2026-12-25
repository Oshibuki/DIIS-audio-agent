#!/usr/bin/env bash
# Target-device E4 runner for the ASR provider (docs/19, V4 runbook).
# Updated in P4-V7 (#48) to launch diis-asr-service with --engine sherpa and the
# diis-asr-harness built in V7. Formal V9 E4 execution belongs to #51.

set -uo pipefail

REPO_ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
BUILD_DIR="${BUILD_DIR:-${REPO_ROOT}/build/native-sherpa}"
MANIFEST=""
HARNESS=""
SERVICE=""
EVIDENCE_ID=""
MODEL_DIR="${DIIS_SHERPA_MODEL_DIR:-}"
NUM_THREADS=2
WAV_ROOT=""
CV_AUDIO_DIR=""
PACE="offline"
DIGITS="keep"
ASSUME_YES=0

while [ $# -gt 0 ]; do
  case "$1" in
    --manifest) MANIFEST="$2"; shift 2 ;;
    --harness) HARNESS="$2"; shift 2 ;;
    --service) SERVICE="$2"; shift 2 ;;
    --evidence-id) EVIDENCE_ID="$2"; shift 2 ;;
    --model-dir) MODEL_DIR="$2"; shift 2 ;;
    --num-threads) NUM_THREADS="$2"; shift 2 ;;
    --wav-root) WAV_ROOT="$2"; shift 2 ;;
    --cv-audio-dir) CV_AUDIO_DIR="$2"; shift 2 ;;
    --pace) PACE="$2"; shift 2 ;;
    --digits) DIGITS="$2"; shift 2 ;;
    --yes) ASSUME_YES=1; shift ;;
    -h|--help) sed -n '2,8p' "${BASH_SOURCE[0]}"; exit 0 ;;
    *) echo "unknown argument: $1" >&2; exit 2 ;;
  esac
done

die() { echo "FAIL: $*" >&2; exit 1; }
step() { echo; echo "== $* =="; }

[ -n "$HARNESS" ] || HARNESS="${BUILD_DIR}/services/asr/diis-asr-harness"
[ -n "$SERVICE" ] || SERVICE="${BUILD_DIR}/services/asr/diis-asr-service"

[ -n "$MANIFEST" ] || die "--manifest is required"
[ -n "$MODEL_DIR" ] || die "--model-dir or DIIS_SHERPA_MODEL_DIR is required"
case "$MODEL_DIR" in /tmp/*|/tmp) die "model dir must not be under /tmp (RK-14)" ;; esac

step "preconditions"
for f in "$MANIFEST" "$HARNESS" "$SERVICE"; do
  [ -e "$f" ] || die "missing: $f"
done
grep -q '^DIIS_BUILD_SHERPA_ASR:BOOL=ON' "${BUILD_DIR}/CMakeCache.txt" 2>/dev/null \
  || echo "WARN: ${BUILD_DIR}/CMakeCache.txt does not show DIIS_BUILD_SHERPA_ASR=ON; confirm build dir"
env -u LD_LIBRARY_PATH ldd "$SERVICE" | grep -E "sherpa|onnxruntime" || die "ldd shows no sherpa (fake engine build?)"
readelf -d "$SERVICE" | grep -q 'NEEDED.*libsherpa-onnx-c-api\.so' \
  || die "$SERVICE is not linked against libsherpa-onnx-c-api.so"
echo "manifest=$MANIFEST"
echo "service=$SERVICE"
echo "model_dir=$MODEL_DIR num_threads=$NUM_THREADS pace=$PACE"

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
  - a single self-consistent sherpa + ONNX Runtime pair resolved via DT_RPATH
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

RUN_TMP=$(mktemp -d "${TMPDIR:-/tmp}/diis-asr-e4.XXXXXX") || die "mktemp failed"
chmod 700 "$RUN_TMP"
SOCK="$RUN_TMP/asr.sock"
SERVICE_PID=""
cleanup() {
  if [ -n "$SERVICE_PID" ] && kill -0 "$SERVICE_PID" 2>/dev/null; then
    kill "$SERVICE_PID" 2>/dev/null
    wait "$SERVICE_PID" 2>/dev/null
  fi
  rm -rf "$RUN_TMP"
}
trap cleanup EXIT INT TERM

set -x
env -u LD_LIBRARY_PATH "$SERVICE" --socket "$SOCK" --engine sherpa \
  --model-dir "$MODEL_DIR" --num-threads "$NUM_THREADS" >"$STDOUT" 2>&1 &
SERVICE_PID=$!
for _ in $(seq 1 100); do
  [ -S "$SOCK" ] && break
  kill -0 "$SERVICE_PID" 2>/dev/null || die "service exited early; see $STDOUT"
  sleep 0.1
done
HARNESS_ARGS=(--manifest "$MANIFEST" --socket "$SOCK" --events "$EVENTS" --pace "$PACE")
[ -n "$WAV_ROOT" ] && HARNESS_ARGS+=(--wav-root "$WAV_ROOT")
[ -n "$CV_AUDIO_DIR" ] && HARNESS_ARGS+=(--cv-audio-dir "$CV_AUDIO_DIR")
"$HARNESS" "${HARNESS_ARGS[@]}" >>"$STDOUT" 2>&1
HARNESS_STATUS=$?
cleanup
SERVICE_PID=""
trap - EXIT INT TERM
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

echo "events:  $EVENTS (not committed to git)"
echo "metrics: $METRICS"
echo "stdout:  $STDOUT"
echo
echo "Next: write evidence/asr/$EVIDENCE_ID.md from templates/EVIDENCE-RECORD-TEMPLATE.md,"
echo "      quoting the command above and the metrics JSON. Never mark E3 output as E4."
