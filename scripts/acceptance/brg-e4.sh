#!/usr/bin/env bash
# P6-V8/V10 (#77/#79) target-machine barge-in E4 runner:
#   TEST-BRG-001  3 x 10 min pure echo (AEC apm, continuous real-TTS PCM playback)
#   TEST-BRG-002  50 zh-barge-true speech interruptions (AEC apm, >=5 s apart)
#   TEST-BRG-003  AEC disabled, 20 acoustic interruptions x 2 entries + explicit stop
#   TEST-BRG-007  stop accepted latency (>=30 stops, 3 staging waterlines)
#   TEST-BRG-008  external-loopback physical silence latency (same 30 stops)
#   TEST-BRG-009  >=2 h playback + zh-barge interference loop (statistical report)
#   TEST-BRG-010  3 volumes x 2 distances x 10 sentences = 60 cell matrix (report)
#
# Profile V / docs/23 run-isolation discipline:
#   * runtime-queried default Sink/Source node.name only (never numeric ids);
#   * device-idle gate before any real audio: refuses when the V4 echo-cancel
#     POC module/processes or another barge-in harness are active;
#   * default-route snapshot before + compare after, restored on drift;
#   * never loads/unloads modules, never writes system config, no sudo;
#   * raw evidence (WAV/JSONL/ledger) stays on the persistent disk directory
#     given by --out-dir; the repository receives only the small summary JSONs;
#   * trap cleanup verifies zero residual harness processes/own nodes.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

CASE=""
OUT=""
SUMMARY=""
FREEZE=""
BUILD="${DIIS_BRG_BUILD:-build/native-brg}"
HARNESS=""
TRIALS_PER_LEVEL=""
CORPUS_ROOT=""
TAKES=""
SPL_JSON=""
TTS_SERVICE_BIN=""
TTS_MODEL_DIR=""
TTS_PCM_DIR=""
while [ $# -gt 0 ]; do
  case "$1" in
    --case) CASE="$2"; shift 2;;
    --out-dir) OUT="$2"; shift 2;;
    --summary-dir) SUMMARY="$2"; shift 2;;
    --freeze) FREEZE="$2"; shift 2;;
    --harness-bin) HARNESS="$2"; shift 2;;
    --build-dir) BUILD="$2"; shift 2;;
    --trials-per-level) TRIALS_PER_LEVEL="$2"; shift 2;;
    --corpus-root) CORPUS_ROOT="$2"; shift 2;;
     --takes) TAKES="$2"; shift 2;;
     --spl-json) SPL_JSON="$2"; shift 2;;
     --tts-service-bin) TTS_SERVICE_BIN="$2"; shift 2;;
     --tts-model-dir) TTS_MODEL_DIR="$2"; shift 2;;
     --tts-pcm-dir) TTS_PCM_DIR="$2"; shift 2;;
     -h|--help)
       echo "usage: scripts/acceptance/brg-e4.sh --case 001|002|003|007-008|009|010|smoke|all --out-dir DIR [--summary-dir DIR] [--freeze FILE] [--harness-bin BIN] [--build-dir DIR] [--trials-per-level N] [--corpus-root DIR] [--takes takes.json] [--spl-json FILE] [--tts-service-bin BIN] [--tts-model-dir DIR] [--tts-pcm-dir DIR]"
       exit 0;;
    *) echo "unknown arg: $1" >&2; exit 2;;
  esac
done
case "$CASE" in
  001|002|003|007-008|009|010|smoke|all) ;;
  *) echo "--case 001|002|003|007-008|009|010|smoke|all required" >&2; exit 2;;
esac
[ -n "$HARNESS" ] || HARNESS="$BUILD/audio-worker/diis_barge_in_harness"
[ -x "$HARNESS" ] || {
  echo "missing harness binary $HARNESS" >&2
  echo "build: cmake -S native -B $BUILD -G Ninja -DDIIS_BUILD_PIPEWIRE_BACKEND=ON [-DDIIS_BUILD_AEC=ON] && cmake --build $BUILD" >&2
  exit 2
}
STAMP="$(date +%Y%m%d-%H%M%S)"
[ -n "$OUT" ] || OUT="${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/${CASE}-${STAMP}"
[ -n "$SUMMARY" ] || SUMMARY="$OUT"
if [ -z "$FREEZE" ] && [ -f "evidence/p6/brg-e4-freeze.json" ]; then
  FREEZE="evidence/p6/brg-e4-freeze.json"
fi
if [ "$CASE" != "smoke" ] && [ -z "$FREEZE" ]; then
  echo "formal E4 requires a threshold/calibration freeze file (--freeze or evidence/p6/brg-e4-freeze.json)" >&2
  exit 2
fi
mkdir -p "$OUT/governance" "$SUMMARY"
[ -f "$FREEZE" ] || FREEZE=""

command -v wpctl >/dev/null && command -v pactl >/dev/null && command -v pw-cli >/dev/null \
  && command -v node >/dev/null && command -v pw-play >/dev/null || {
  echo "need wpctl + pactl + pw-cli + node + pw-play" >&2; exit 2;
}
wpctl status >/dev/null 2>&1 || { echo "PipeWire user instance not reachable" >&2; exit 2; }

PRE_SINK="$(pactl get-default-sink)"
PRE_SOURCE="$(pactl get-default-source)"
PRE_EC_MODULES="$(pactl list short modules | awk '/echo[-_]cancel/ {print $1}' | sort)"
RESTORED="false"
cleanup() {
  local now_sink now_source
  now_sink="$(pactl get-default-sink || true)"
  now_source="$(pactl get-default-source || true)"
  if [ "$now_sink" != "$PRE_SINK" ]; then pactl set-default-sink "$PRE_SINK" || true; RESTORED="true"; fi
  if [ "$now_source" != "$PRE_SOURCE" ]; then pactl set-default-source "$PRE_SOURCE" || true; RESTORED="true"; fi
}
trap cleanup EXIT

wpctl status > "$OUT/governance/wpctl-before.txt"
{
  echo "time: $(date -Is)"
  echo "case: $CASE"
  echo "default_sink_node: $PRE_SINK"
  echo "default_source_node: $PRE_SOURCE"
  echo "harness: $HARNESS"
  echo "freeze: ${FREEZE:-<driver-defaults>}"
  uname -srm
  node --version
  echo "sink_volume_readonly: $(wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null || true)"
  echo "source_volume_readonly: $(wpctl get-volume @DEFAULT_AUDIO_SOURCE@ 2>/dev/null || true)"
} > "$OUT/governance/env.txt"

check_idle() {
  local busy=""
  local mods
  mods="$(pactl list short modules | grep -iE 'echo[-_]cancel' || true)"
  if [ -n "$mods" ]; then busy="echo-cancel module loaded: $mods"; fi
  local procs
  procs="$(pgrep -af 'aec-poc-pw|aec-poc|p6-v4|zh-barge-record|echo[-_]cancel|diis_barge_in_harness|diis-tts-ltvox|tts-e4-0' | grep -v "brg-e4" || true)"
  if [ -n "$procs" ]; then busy="${busy}${busy:+; }competing audio processes: $procs"; fi
  if [ -n "$busy" ]; then
    echo "DEVICE BUSY: $busy" | tee -a "$OUT/governance/idle-check.txt" >&2
    return 3
  fi
  echo "idle $(date -Is): no echo-cancel module, no competing audio processes" \
    >> "$OUT/governance/idle-check.txt"
  return 0
}

DRIVER_RC=0
run_case() {
  local c="$1"
  check_idle || { DRIVER_RC=3; return 0; }
  local driver_args=(
    --case "$c" --out-dir "$OUT" --summary-dir "$SUMMARY"
    --harness-bin "$HARNESS" --sink "$PRE_SINK" --capture-source "$PRE_SOURCE"
  )
  [ -n "$FREEZE" ] && driver_args+=(--freeze "$FREEZE")
  [ -n "$TRIALS_PER_LEVEL" ] && driver_args+=(--trials-per-level "$TRIALS_PER_LEVEL")
  [ -n "$CORPUS_ROOT" ] && driver_args+=(--corpus-root "$CORPUS_ROOT")
  [ -n "$TAKES" ] && driver_args+=(--takes "$TAKES")
  [ -n "$SPL_JSON" ] && driver_args+=(--spl-json "$SPL_JSON")
  [ -n "$TTS_SERVICE_BIN" ] && driver_args+=(--tts-service-bin "$TTS_SERVICE_BIN")
  [ -n "$TTS_MODEL_DIR" ] && driver_args+=(--tts-model-dir "$TTS_MODEL_DIR")
  [ -n "$TTS_PCM_DIR" ] && driver_args+=(--tts-pcm-dir "$TTS_PCM_DIR")
  echo "== driver case=$c"
  local drc=0
  node --experimental-strip-types scripts/acceptance/brg-e4-driver.ts "${driver_args[@]}" || drc=$?
  local driver_json summary_out
  case "$c" in
    001) driver_json="$OUT/EV-BRG-001-driver.json"; summary_out="$SUMMARY/EV-BRG-001-summary.json";;
    002) driver_json="$OUT/EV-BRG-002-driver.json"; summary_out="$SUMMARY/EV-BRG-002-summary.json";;
    003) driver_json="$OUT/EV-BRG-003-driver.json"; summary_out="$SUMMARY/EV-BRG-003-summary.json";;
    007-008) driver_json="$OUT/EV-BRG-007-008-driver.json"; summary_out="$SUMMARY/EV-BRG-007-008-summary.json";;
    009) driver_json="$OUT/EV-BRG-009-driver.json"; summary_out="$SUMMARY/EV-BRG-009-summary.json";;
    010) driver_json="$OUT/EV-BRG-010-driver.json"; summary_out="$SUMMARY/EV-BRG-010-summary.json";;
    smoke) driver_json="$OUT/EV-BRG-SMOKE-driver.json"; summary_out="$SUMMARY/EV-BRG-SMOKE-summary.json";;
    *) echo "unknown case $c" >&2; exit 2;;
  esac
  if [ ! -f "$driver_json" ]; then
    echo "driver produced no $driver_json" >&2
    DRIVER_RC=1
    return 0
  fi
  local arc=0
  local freeze_args=()
  [ -n "$FREEZE" ] && freeze_args+=(--freeze "$FREEZE")
  .venv/bin/python scripts/acceptance/brg-e4.py --case "$c" \
    --driver-json "$driver_json" --raw-dir "$OUT" "${freeze_args[@]}" \
    --summary-out "$summary_out" || arc=$?
  if [ "$drc" -ne 0 ] || [ "$arc" -ne 0 ]; then DRIVER_RC=1; fi
}

if [ "$CASE" = "all" ]; then
  for one_case in 003 007-008 001 002 010 009; do
    run_case "$one_case"
    if [ "$DRIVER_RC" = "3" ]; then break; fi
    if [ "$DRIVER_RC" -ne 0 ]; then break; fi
  done
else
  run_case "$CASE"
fi

cleanup
POST_SINK="$(pactl get-default-sink)"
POST_SOURCE="$(pactl get-default-source)"
wpctl status > "$OUT/governance/wpctl-after.txt"
RESIDUAL_PROCS="$(pgrep -af 'diis_barge_in_harness' || true)"
POST_EC_MODULES="$(pactl list short modules | awk '/echo[-_]cancel/ {print $1}' | sort)"
RESIDUAL_MODULES="$(comm -13 <(printf '%s\n' "$PRE_EC_MODULES") <(printf '%s\n' "$POST_EC_MODULES") | sed '/^$/d' || true)"
RESIDUAL_NODES="$(pw-cli ls Node 2>/dev/null | grep -cE 'diis-tts-playback-harness|diis-audio-worker' || true)"
ROUTE_OK="true"
[ "$POST_SINK" = "$PRE_SINK" ] || ROUTE_OK="false"
[ "$POST_SOURCE" = "$PRE_SOURCE" ] || ROUTE_OK="false"
{
  echo "post_default_sink_node: $POST_SINK"
  echo "post_default_source_node: $POST_SOURCE"
  echo "restored_on_drift: $RESTORED"
  echo "residual_harness_procs: ${RESIDUAL_PROCS:-none}"
  echo "pre_existing_echo_cancel_modules: ${PRE_EC_MODULES:-none}"
  echo "residual_echo_cancel_modules: ${RESIDUAL_MODULES:-none}"
  echo "residual_barge_node_count: $RESIDUAL_NODES"
  echo "driver_rc: $DRIVER_RC"
} > "$OUT/governance/cleanup.txt"
cat > "$OUT/governance/governance.json" <<EOF
{
  "case": "$CASE",
  "default_sink_node": "$PRE_SINK",
  "default_source_node": "$PRE_SOURCE",
  "route_unchanged": $( [ "$ROUTE_OK" = "true" ] && echo true || echo false ),
  "restored_on_drift": $( [ "$RESTORED" = "true" ] && echo true || echo false ),
  "residual_harness_procs": $( [ -z "$RESIDUAL_PROCS" ] && echo 0 || echo 1 ),
  "pre_existing_echo_cancel_modules": $( [ -z "$PRE_EC_MODULES" ] && echo 0 || echo 1 ),
  "residual_echo_cancel_modules": $( [ -z "$RESIDUAL_MODULES" ] && echo 0 || echo 1 ),
  "residual_barge_nodes": $RESIDUAL_NODES,
  "device_busy": $( [ "$DRIVER_RC" = "3" ] && echo true || echo false ),
  "driver_rc": $DRIVER_RC
}
EOF
cp "$OUT/governance/governance.json" "$SUMMARY/governance.json"
echo "BRG E4 case=$CASE rc=$DRIVER_RC raw=$OUT summary=$SUMMARY"
if [ "$DRIVER_RC" = "3" ]; then echo "DEVICE BUSY: measurement not run"; fi
if [ "$ROUTE_OK" != "true" ] || [ -n "$RESIDUAL_PROCS" ] || [ -n "$RESIDUAL_MODULES" ] || [ "$RESIDUAL_NODES" != "0" ]; then
  echo "FAIL: isolation check" >&2
  exit 1
fi
exit "$DRIVER_RC"
