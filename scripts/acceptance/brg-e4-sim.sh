#!/usr/bin/env bash
# P6 software-simulation barge-in runner (DEC-P6-013, E3 only, NOT E4).
#
# Builds a pure-CPU virtual acoustic loop on PipeWire:
#   diis-sim-playback (null-sink, harness playback target)
#     -> module-loopback (diis-sim-playback.monitor -> diis-sim-mic, latency 5 ms)
#   diis-sim-mic (null-sink; capture source = diis-sim-mic.monitor)
#   near-end injection: pw-play --target=0 + own-stream pw-link -> diis-sim-mic
# Simulated path attenuation (default 0.25 = -12.04 dB) is applied as a
# linear-equivalent tone-level scale in evidence/p6/brg-e4-sim-freeze.json
# (module-loopback is unity; NO device/stream volume API is used).
#
# The script ONLY loads/unloads its own modules, never changes default
# sink/source or volumes, never touches the pre-existing foreign null-sink,
# and relinks ONLY our own harness stream ports (WirePlumber default policy
# ignores explicit target mechanisms on this target machine, see
# core/pipewire_playback_sink.cpp:55-63). Raw artifacts stay on persistent
# disk; the repository receives only the small E3 summary JSON.
#
# Usage:
#   scripts/acceptance/brg-e4-sim.sh --case 001|002|003|007-008|009|010|smoke|all \
#       [--out-dir DIR] [--summary-dir DIR] [--freeze FILE] [--harness-bin BIN] \
#       [--build-dir DIR] [--trials-per-level N] [--corpus-root DIR] [--takes FILE] \
#       [--spl-json FILE] [--tts-service-bin BIN] [--tts-model-dir DIR] [--tts-pcm-dir DIR]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

CASE=""
OUT=""
SUMMARY_DIR="evidence/p6"
FREEZE="evidence/p6/brg-e4-sim-freeze.json"
FORMAL_FREEZE="evidence/p6/brg-e4-freeze.json"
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
    --summary-dir) SUMMARY_DIR="$2"; shift 2;;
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
      echo "usage: scripts/acceptance/brg-e4-sim.sh --case 001|002|003|007-008|009|010|smoke|all [--out-dir DIR] [--summary-dir DIR] [--freeze FILE] [--harness-bin BIN] [--build-dir DIR] [--trials-per-level N] [--corpus-root DIR] [--takes FILE] [--spl-json FILE] [--tts-service-bin BIN] [--tts-model-dir DIR] [--tts-pcm-dir DIR]"
      exit 0;;
    *) echo "unknown arg: $1" >&2; exit 2;;
  esac
done
case "$CASE" in
  001|002|003|007-008|009|010|smoke|all) ;;
  *) echo "--case 001|002|003|007-008|009|010|smoke|all required (E3 software simulation)" >&2; exit 2;;
esac

if [ "$CASE" = "all" ]; then
  ALL_RC=0
  for one_case in 003 007-008 001 002 010 009; do
    args=(--case "$one_case" --summary-dir "$SUMMARY_DIR" --freeze "$FREEZE"
      --build-dir "$BUILD")
    [ -n "$OUT" ] && args+=(--out-dir "$OUT/$one_case")
    [ -n "$HARNESS" ] && args+=(--harness-bin "$HARNESS")
    [ -n "$TRIALS_PER_LEVEL" ] && args+=(--trials-per-level "$TRIALS_PER_LEVEL")
    [ -n "$CORPUS_ROOT" ] && args+=(--corpus-root "$CORPUS_ROOT")
    [ -n "$TAKES" ] && args+=(--takes "$TAKES")
    [ -n "$SPL_JSON" ] && args+=(--spl-json "$SPL_JSON")
    [ -n "$TTS_SERVICE_BIN" ] && args+=(--tts-service-bin "$TTS_SERVICE_BIN")
    [ -n "$TTS_MODEL_DIR" ] && args+=(--tts-model-dir "$TTS_MODEL_DIR")
    [ -n "$TTS_PCM_DIR" ] && args+=(--tts-pcm-dir "$TTS_PCM_DIR")
    echo "== sim all: case=$one_case"
    "$ROOT/scripts/acceptance/brg-e4-sim.sh" "${args[@]}" || { ALL_RC=$?; break; }
  done
  exit "$ALL_RC"
fi

DATA_BASE="${XDG_DATA_HOME:-$HOME/.local/share}"
case "$CASE" in
  001|002|009|010)
    [ -n "$CORPUS_ROOT" ] || CORPUS_ROOT="$DATA_BASE/diis/corpus/zh-barge-sim"
    [ -n "$TAKES" ] || TAKES="$CORPUS_ROOT/takes.json"
    [ -n "$TTS_SERVICE_BIN" ] || TTS_SERVICE_BIN="build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service"
    [ -n "$TTS_PCM_DIR" ] || TTS_PCM_DIR="$DATA_BASE/diis/corpus/brg-playback-tts"
    if [ "$CASE" = "010" ] && [ -z "$SPL_JSON" ]; then
      SPL_JSON="$CORPUS_ROOT/010-spl-sim.json"
    fi
    [ -x "$TTS_SERVICE_BIN" ] || {
      echo "missing TTS service binary $TTS_SERVICE_BIN (or pass --tts-service-bin)" >&2; exit 2; }
    [ -f "$TAKES" ] || { echo "missing simulation takes manifest $TAKES (or pass --takes)" >&2; exit 2; }
    [ -d "$CORPUS_ROOT" ] || { echo "missing simulation corpus root $CORPUS_ROOT" >&2; exit 2; }
    ;;
esac
if [ "$CASE" = "010" ]; then
  [ -f "$SPL_JSON" ] || {
    echo "missing simulation SPL manifest $SPL_JSON (or pass --spl-json)" >&2; exit 2; }
fi
[ -n "$HARNESS" ] || HARNESS="$BUILD/audio-worker/diis_barge_in_harness"
[ -x "$HARNESS" ] || {
  echo "missing harness binary $HARNESS" >&2
  echo "build: cmake -S native -B $BUILD -G Ninja -DDIIS_BUILD_PIPEWIRE_BACKEND=ON -DDIIS_BUILD_AEC=ON && cmake --build $BUILD --target diis_barge_in_harness" >&2
  exit 2
}
[ -f "$FREEZE" ] || { echo "missing simulation freeze $FREEZE" >&2; exit 2; }
command -v pactl >/dev/null && command -v pw-cli >/dev/null && command -v pw-link >/dev/null \
  && command -v wpctl >/dev/null && command -v pw-play >/dev/null && command -v node >/dev/null \
  && [ -x .venv/bin/python ] || {
  echo "need pactl + pw-cli + pw-link + wpctl + pw-play + node + .venv python" >&2; exit 2;
}
wpctl status >/dev/null 2>&1 || { echo "PipeWire user instance not reachable" >&2; exit 2; }

STAMP="$(date +%Y%m%d-%H%M%S)"
[ -n "$OUT" ] || OUT="${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/brg-sim/${CASE}-${STAMP}"
case "$(realpath -m "$OUT")" in
  /tmp|/tmp/*|/var/tmp|/var/tmp/*)
    echo "simulation raw directory must be on persistent disk (not /tmp): $OUT" >&2; exit 2;;
esac
mkdir -p "$OUT/governance" "$SUMMARY_DIR"

PB_MOD=""
MIC_MOD=""
LB_MOD=""
RELINK_PID=""
RESTORED="false"
cleanup() {
  if [ -n "$RELINK_PID" ]; then
    kill "$RELINK_PID" 2>/dev/null || true
    wait "$RELINK_PID" 2>/dev/null || true
    RELINK_PID=""
  fi
  if [ -n "$LB_MOD" ]; then pactl unload-module "$LB_MOD" 2>/dev/null || true; LB_MOD=""; fi
  if [ -n "$MIC_MOD" ]; then pactl unload-module "$MIC_MOD" 2>/dev/null || true; MIC_MOD=""; fi
  if [ -n "$PB_MOD" ]; then pactl unload-module "$PB_MOD" 2>/dev/null || true; PB_MOD=""; fi
  if [ -n "${PRE_SINK:-}" ]; then
    local now_sink now_source
    now_sink="$(pactl get-default-sink 2>/dev/null || true)"
    now_source="$(pactl get-default-source 2>/dev/null || true)"
    if [ "$now_sink" != "$PRE_SINK" ]; then pactl set-default-sink "$PRE_SINK" 2>/dev/null || true; RESTORED="true"; fi
    if [ "$now_source" != "$PRE_SOURCE" ]; then pactl set-default-source "$PRE_SOURCE" 2>/dev/null || true; RESTORED="true"; fi
  fi
}
trap cleanup EXIT
trap 'exit 130' INT TERM

PRE_SINK="$(pactl get-default-sink)"
PRE_SOURCE="$(pactl get-default-source)"
PRE_SINK_VOL="$(wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null || true)"
PRE_SOURCE_VOL="$(wpctl get-volume @DEFAULT_AUDIO_SOURCE@ 2>/dev/null || true)"
PRE_MODULES="$(pactl list short modules | awk '{print $1}' | sort)"
PRE_MODULE_SNAPSHOT="$(pactl list short modules | sort)"

if ! .venv/bin/python scripts/acceptance/brg_e4_sim_lib.py \
      --check-freeze "$FREEZE" --formal "$FORMAL_FREEZE" \
      > "$OUT/governance/freeze-check.txt" 2>&1; then
  cat "$OUT/governance/freeze-check.txt" >&2
  echo "simulation freeze validation failed" >&2
  exit 2
fi

if pw-cli ls Node 2>/dev/null | grep -qE 'diis-sim-(playback|mic)'; then
  echo "DEVICE BUSY: pre-existing diis-sim-* node(s) found; refuse to touch them" >&2; exit 3
fi
if pactl list short modules | grep -qE 'sink_name=diis-sim-(playback|mic)'; then
  echo "DEVICE BUSY: pre-existing diis-sim-* module found; refuse to touch it" >&2; exit 3
fi
if pgrep -af 'diis_barge_in_harness --' | grep -v 'brg-e4-sim' >/dev/null 2>&1; then
  echo "DEVICE BUSY: another diis_barge_in_harness process is running" >&2; exit 3
fi
if pgrep -af 'brg-e4-sim-relink.py' >/dev/null 2>&1; then
  echo "DEVICE BUSY: another simulation relinker is running" >&2; exit 3
fi

SIM_JSON="$(.venv/bin/python - "$FREEZE" <<'PY'
import json, sys
f = json.load(open(sys.argv[1], encoding="utf-8"))
s = f["simulation"]
print(json.dumps({
    "playback_sink": s["playback_sink"], "mic_sink": s["mic_sink"],
    "capture_source": s["capture_source"], "loopback_source": s["loopback_source"],
    "loopback_sink": s["loopback_sink"], "latency_msec": int(s["loopback_latency_msec"]),
    "gain": s["echo_path_gain"], "tone_level": f["playback_tone_level"],
    "dec": f["dec"], "recorded_at": f["recorded_at"],
}))
PY
)"
json_field() { printf '%s' "$SIM_JSON" | .venv/bin/python -c "import json,sys; print(json.load(sys.stdin)[sys.argv[1]])" "$1"; }
PLAYBACK_SINK="$(json_field playback_sink)"
MIC_SINK="$(json_field mic_sink)"
CAPTURE_SOURCE="$(json_field capture_source)"
LATENCY_MS="$(json_field latency_msec)"
GAIN="$(json_field gain)"
TONE_LEVEL="$(json_field tone_level)"

{
  echo "time: $(date -Is)"
  echo "case: $CASE"
  echo "evidence_level: E3-sim (software simulation; NOT E4)"
  echo "freeze: $FREEZE ($(json_field dec) recorded_at=$(json_field recorded_at))"
  echo "harness: $HARNESS"
  echo "sim_playback_sink: $PLAYBACK_SINK"
  echo "sim_mic_sink: $MIC_SINK"
  echo "sim_capture_source: $CAPTURE_SOURCE"
  echo "sim_loopback_latency_msec: $LATENCY_MS"
  echo "sim_echo_path_gain: $GAIN (applied to source level; playback_tone_level=$TONE_LEVEL)"
  [ -n "$CORPUS_ROOT" ] && echo "sim_corpus_root: $CORPUS_ROOT"
  [ -n "$TAKES" ] && echo "sim_takes: $TAKES"
  [ -n "$SPL_JSON" ] && echo "sim_spl_json: $SPL_JSON"
  [ -n "$TTS_SERVICE_BIN" ] && echo "tts_service_bin: $TTS_SERVICE_BIN"
  [ -n "$TTS_MODEL_DIR" ] && echo "tts_model_dir: $TTS_MODEL_DIR"
  echo "pre_default_sink_node: $PRE_SINK"
  echo "pre_default_source_node: $PRE_SOURCE"
  echo "pre_sink_volume_readonly: $PRE_SINK_VOL"
  echo "pre_source_volume_readonly: $PRE_SOURCE_VOL"
  uname -srm
  node --version
  pw-cli --version 2>/dev/null || true
} > "$OUT/governance/env.txt"

# ---- own simulation nodes (records only our module ids for the trap) ----
PB_MOD="$(pactl load-module module-null-sink sink_name="$PLAYBACK_SINK" \
  sink_properties="node.description='DIIS P6 simulation playback sink'")"
MIC_MOD="$(pactl load-module module-null-sink sink_name="$MIC_SINK" \
  sink_properties="node.description='DIIS P6 simulation microphone sink'")"
LB_MOD="$(pactl load-module module-loopback \
  source="$PLAYBACK_SINK.monitor" sink="$MIC_SINK" \
  latency_msec="$LATENCY_MS" source_dont_move=true sink_dont_move=true)"
for mod in "$PB_MOD" "$MIC_MOD" "$LB_MOD"; do
  case "$mod" in ''|*[!0-9]*) echo "unexpected pactl module id: $mod" >&2; exit 1;; esac
done
LOADED_MODS="$PB_MOD $MIC_MOD $LB_MOD"

for _ in $(seq 1 200); do
  if pactl list short sinks | awk '{print $2}' | grep -qx "$PLAYBACK_SINK" \
     && pactl list short sinks | awk '{print $2}' | grep -qx "$MIC_SINK" \
     && pactl list short sources | awk '{print $2}' | grep -qx "$CAPTURE_SOURCE"; then
    break
  fi
  sleep 0.01
done
pactl list short sinks | awk '{print $2}' | grep -qx "$PLAYBACK_SINK" || {
  echo "sim playback sink did not appear" >&2; exit 1; }
pactl list short sinks | awk '{print $2}' | grep -qx "$MIC_SINK" || {
  echo "sim mic sink did not appear" >&2; exit 1; }
pactl list short sources | awk '{print $2}' | grep -qx "$CAPTURE_SOURCE" || {
  echo "sim capture source did not appear" >&2; exit 1; }

wpctl status > "$OUT/governance/wpctl-before.txt"
pw-link -l > "$OUT/governance/links-setup.txt"
{
  echo "playback_sink_module: $PB_MOD"
  echo "mic_sink_module: $MIC_MOD"
  echo "loopback_module: $LB_MOD"
  echo "nodes: $PLAYBACK_SINK $MIC_SINK $CAPTURE_SOURCE"
  echo "loopback_links:"
  pw-link -l | grep -E 'loopback|diis-sim' || true
} >> "$OUT/governance/env.txt"
# Connectivity assertions: loopback must actually bridge monitor -> mic.
grep -q "$PLAYBACK_SINK:monitor_FL" "$OUT/governance/links-setup.txt" \
  && grep -q "$MIC_SINK:playback_FL" "$OUT/governance/links-setup.txt" \
  && grep -q 'input\.loopback' "$OUT/governance/links-setup.txt" \
  && grep -q 'output\.loopback' "$OUT/governance/links-setup.txt" || {
  echo "loopback connectivity assertion failed (see $OUT/governance/links-setup.txt)" >&2; exit 1; }

# ---- own-stream relinker: WirePlumber policy ignores target.object ----
.venv/bin/python scripts/acceptance/brg-e4-sim-relink.py \
  --log "$OUT/governance/relink.log" --ready-file "$OUT/governance/relink.ready" &
RELINK_PID=$!
for _ in $(seq 1 300); do
  [ -f "$OUT/governance/relink.ready" ] && break
  sleep 0.01
done
if [ ! -f "$OUT/governance/relink.ready" ]; then
  echo "relinker did not become ready" >&2; exit 1
fi

# ---- run the existing driver in explicit --simulation mode ----
DRIVER_ARGS=(--case "$CASE" --simulation --out-dir "$OUT" --summary-dir "$OUT"
  --freeze "$FREEZE" --harness-bin "$HARNESS"
  --sink "$PLAYBACK_SINK" --capture-source "$CAPTURE_SOURCE")
[ -n "$TRIALS_PER_LEVEL" ] && DRIVER_ARGS+=(--trials-per-level "$TRIALS_PER_LEVEL")
[ -n "$CORPUS_ROOT" ] && DRIVER_ARGS+=(--corpus-root "$CORPUS_ROOT")
[ -n "$TAKES" ] && DRIVER_ARGS+=(--takes "$TAKES")
[ -n "$SPL_JSON" ] && DRIVER_ARGS+=(--spl-json "$SPL_JSON")
[ -n "$TTS_SERVICE_BIN" ] && DRIVER_ARGS+=(--tts-service-bin "$TTS_SERVICE_BIN")
[ -n "$TTS_MODEL_DIR" ] && DRIVER_ARGS+=(--tts-model-dir "$TTS_MODEL_DIR")
[ -n "$TTS_PCM_DIR" ] && DRIVER_ARGS+=(--tts-pcm-dir "$TTS_PCM_DIR")
echo "== sim driver case=$CASE (E3-sim; sink=$PLAYBACK_SINK capture=$CAPTURE_SOURCE)"
set +e
node --experimental-strip-types scripts/acceptance/brg-e4-driver.ts "${DRIVER_ARGS[@]}"
DRC=$?
set -e

# Stop the relinker and unload only our own modules before analyzing.
cleanup
POST_SINK="$(pactl get-default-sink)"
POST_SOURCE="$(pactl get-default-source)"
POST_SINK_VOL="$(wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null || true)"
POST_SOURCE_VOL="$(wpctl get-volume @DEFAULT_AUDIO_SOURCE@ 2>/dev/null || true)"
POST_MODULES="$(pactl list short modules | awk '{print $1}' | sort)"
POST_MODULE_SNAPSHOT="$(pactl list short modules | sort)"
wpctl status > "$OUT/governance/wpctl-after.txt"
RESIDUAL_PROCS="$(pgrep -af 'diis_barge_in_harness --' | grep -v 'brg-e4-sim' || true)"
RESIDUAL_OWN_MODULES="$(pactl list short modules | awk -v ids="$LOADED_MODS" '
  BEGIN { n = split(ids, a, " "); for (i = 1; i <= n; i++) want[a[i]] = 1 }
  want[$1] { c++ }
  END { print c + 0 }')"
RESIDUAL_NODES="$(pw-cli ls Node 2>/dev/null | grep -cE 'diis-sim-(playback|mic)' || true)"
ROUTE_OK="true"
[ "$POST_SINK" = "$PRE_SINK" ] || ROUTE_OK="false"
[ "$POST_SOURCE" = "$PRE_SOURCE" ] || ROUTE_OK="false"
FOREIGN_MODULES_OK="true"
[ "$POST_MODULE_SNAPSHOT" = "$PRE_MODULE_SNAPSHOT" ] || FOREIGN_MODULES_OK="false"
VOLUME_OK="true"
[ "$POST_SINK_VOL" = "$PRE_SINK_VOL" ] || VOLUME_OK="false"
[ "$POST_SOURCE_VOL" = "$PRE_SOURCE_VOL" ] || VOLUME_OK="false"
{
  echo "post_default_sink_node: $POST_SINK"
  echo "post_default_source_node: $POST_SOURCE"
  echo "post_sink_volume_readonly: $POST_SINK_VOL"
  echo "post_source_volume_readonly: $POST_SOURCE_VOL"
  echo "restored_on_drift: $RESTORED"
  echo "residual_harness_procs: ${RESIDUAL_PROCS:-none}"
  echo "residual_own_modules: $RESIDUAL_OWN_MODULES"
  echo "residual_sim_nodes: $RESIDUAL_NODES"
  echo "module_set_unchanged: $FOREIGN_MODULES_OK"
  echo "volume_unchanged: $VOLUME_OK"
  echo "driver_rc: $DRC"
} > "$OUT/governance/cleanup.txt"
cat > "$OUT/governance/governance.json" <<EOF
{
  "case": "$CASE",
  "simulation": true,
  "evidence_level": "E3",
  "formal_e4": false,
  "freeze_dec": "$(json_field dec)",
  "freeze_recorded_at": "$(json_field recorded_at)",
  "out_dir_basename": "$(basename "$OUT")",
  "playback_sink": "$PLAYBACK_SINK",
  "mic_sink": "$MIC_SINK",
  "capture_source": "$CAPTURE_SOURCE",
  "loopback_latency_msec": $LATENCY_MS,
  "echo_path_gain": $GAIN,
  "playback_tone_level": $TONE_LEVEL,
  "default_sink_unchanged": $( [ "$POST_SINK" = "$PRE_SINK" ] && echo true || echo false ),
  "default_source_unchanged": $( [ "$POST_SOURCE" = "$PRE_SOURCE" ] && echo true || echo false ),
  "restored_on_drift": $( [ "$RESTORED" = "true" ] && echo true || echo false ),
  "device_volumes_unchanged": $VOLUME_OK,
  "foreign_modules_unchanged": $FOREIGN_MODULES_OK,
  "residual_own_modules": $RESIDUAL_OWN_MODULES,
  "residual_sim_nodes": ${RESIDUAL_NODES:-0},
  "residual_harness_procs": $( [ -z "$RESIDUAL_PROCS" ] && echo 0 || echo 1 ),
  "driver_rc": $DRC
}
EOF

case "$CASE" in
  001) driver_json="$OUT/EV-BRG-001-driver.json";;
  002) driver_json="$OUT/EV-BRG-002-driver.json";;
  003) driver_json="$OUT/EV-BRG-003-driver.json";;
  007-008) driver_json="$OUT/EV-BRG-007-008-driver.json";;
  009) driver_json="$OUT/EV-BRG-009-driver.json";;
  010) driver_json="$OUT/EV-BRG-010-driver.json";;
  smoke) driver_json="$OUT/EV-BRG-SMOKE-driver.json";;
esac
SUMMARY_OUT="$SUMMARY_DIR/sim-$CASE.json"
ARC=0
if [ -f "$driver_json" ]; then
  set +e
  .venv/bin/python scripts/acceptance/brg-e4.py --case "$CASE" --simulation \
    --driver-json "$driver_json" --raw-dir "$OUT" --freeze "$FREEZE" \
    --summary-out "$SUMMARY_OUT"
  ARC=$?
  set -e
else
  echo "driver produced no $driver_json" >&2
  ARC=1
fi

ISOLATION_OK="true"
if [ "$ROUTE_OK" != "true" ] || [ "$FOREIGN_MODULES_OK" != "true" ] || [ "$VOLUME_OK" != "true" ] \
   || [ -n "$RESIDUAL_PROCS" ] || [ "$RESIDUAL_OWN_MODULES" != "0" ] || [ "${RESIDUAL_NODES:-0}" != "0" ]; then
  ISOLATION_OK="false"
fi
RUNNER_EXIT=0
if [ "$DRC" -ne 0 ] || [ "$ARC" -ne 0 ] || [ "$ISOLATION_OK" != "true" ]; then
  RUNNER_EXIT=1
fi

if [ -f "$SUMMARY_OUT" ]; then
  .venv/bin/python - "$SUMMARY_OUT" "$OUT/governance/governance.json" "$ISOLATION_OK" "$RUNNER_EXIT" <<'PY'
import json, sys
summary_path, gov_path, isolation_ok, runner_exit = (
    sys.argv[1], sys.argv[2], sys.argv[3] == "true", int(sys.argv[4]))
summary = json.load(open(summary_path, encoding="utf-8"))
summary["governance"] = json.load(open(gov_path, encoding="utf-8"))
summary["isolation_ok"] = isolation_ok
summary["runner_exit"] = runner_exit
with open(summary_path, "w", encoding="utf-8") as handle:
    json.dump(summary, handle, ensure_ascii=False, indent=2)
    handle.write("\n")
PY
fi

echo "BRG SIM (E3, non-E4) case=$CASE driver_rc=$DRC analyzer_rc=$ARC isolation_ok=$ISOLATION_OK runner_exit=$RUNNER_EXIT raw=$OUT summary=$SUMMARY_OUT"
if [ "$ISOLATION_OK" != "true" ]; then
  echo "FAIL: simulation isolation check (see $OUT/governance/cleanup.txt)" >&2
fi
exit "$RUNNER_EXIT"
