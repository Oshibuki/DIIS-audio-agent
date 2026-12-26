#!/usr/bin/env bash
# P6-V4 (issue #73) AEC route B POC — runtime module-echo-cancel load/unload,
# Profile V snapshot/diff assertions, same-material dual-route capture and
# probe analysis (non-TEST-ID evaluation evidence for OQ-07 / ADR-021).
#
# Discipline:
#  * zero persistent system config changes; module loaded at runtime only;
#  * all audio stays in self-created transient null-sinks; the physical default
#    sink/source and pre-existing nodes (e.g. foreign null-sink) are never
#    targeted or destroyed;
#  * default routes are snapshotted, restored on exit and diff-asserted;
#  * audio PCM stays on the persistent disk (never in git); only metrics JSON
#    is copied to evidence by explicit --evidence-out.
#
# Usage:
#   scripts/acceptance/aec-poc-pw.sh [--out-dir DIR] [--probe PATH]
#     [--ref-seconds 20] [--loops 1] [--smoke]
#     [--evidence-out PATH] [--csv-out PATH]
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"
PY="${PYTHON:-python3}"
PROBE_DEFAULT="$ROOT/build/native-aec/audio-worker/diis_aec_poc_probe"
[ -x "$PROBE_DEFAULT" ] || PROBE_DEFAULT="$ROOT/build/native-p6v4-aec/audio-worker/diis_aec_poc_probe"
PROBE="$PROBE_DEFAULT"
REF_SECONDS=20
LOOPS=1
NOISE_SECONDS=30
SMOKE=0
OUT_DIR=""
EVIDENCE_OUT=""
CSV_OUT=""
DELAY_MS=20
TAIL_FRAMES=30

while [ $# -gt 0 ]; do
  case "$1" in
    --out-dir) OUT_DIR="$2"; shift 2 ;;
    --probe) PROBE="$2"; shift 2 ;;
    --ref-seconds) REF_SECONDS="$2"; shift 2 ;;
    --loops) LOOPS="$2"; shift 2 ;;
    --noise-seconds) NOISE_SECONDS="$2"; shift 2 ;;
    --smoke) SMOKE=1; shift ;;
    --evidence-out) EVIDENCE_OUT="$2"; shift 2 ;;
    --csv-out) CSV_OUT="$2"; shift 2 ;;
    --delay-ms) DELAY_MS="$2"; shift 2 ;;
    *) echo "unknown arg: $1" >&2; exit 2 ;;
  esac
done

if [ -z "$OUT_DIR" ]; then
  OUT_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/diis/eval/aec-poc/run-$(date -u +%Y%m%dT%H%M%SZ)"
fi
mkdir -p "$OUT_DIR"
OUT_DIR="$(realpath "$OUT_DIR")"
case "$OUT_DIR" in
  /tmp/*|/var/tmp/*) echo "refusing /tmp output dir for POC audio: $OUT_DIR" >&2; exit 2 ;;
esac
case "$OUT_DIR" in
  "$ROOT"/*) echo "refusing repository output dir for POC audio: $OUT_DIR" >&2; exit 2 ;;
esac
mkdir -p "$OUT_DIR/snapshots" "$OUT_DIR/proc" "$OUT_DIR/logs"

for tool in pactl pw-cli pw-dump pw-link pacat parec $PY; do
  command -v "$tool" >/dev/null || { echo "missing required tool: $tool" >&2; exit 2; }
done
if [ "$SMOKE" -eq 0 ] && [ ! -x "$PROBE" ]; then
  echo "probe not built: $PROBE (run: cmake -S native -B build/native-aec -G Ninja -DDIIS_BUILD_AEC=ON && cmake --build build/native-aec)" >&2
  exit 2
fi

PRE_SINK="$(pactl get-default-sink)"
PRE_SOURCE="$(pactl get-default-source)"
echo "[poc] default route snapshot: sink=$PRE_SINK source=$PRE_SOURCE"
echo "[poc] out dir: $OUT_DIR"
STARTED_AT="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
STARTED_UNIX="$(date +%s)"

$PY "$ROOT/scripts/acceptance/aec_poc_snapshot.py" snapshot \
  --out "$OUT_DIR/snapshots/pre.json"
$PY "$ROOT/scripts/acceptance/aec_poc_proc.py" snapshot \
  --out "$OUT_DIR/proc/01_pre_load.json"

NULL_MOD=""
EC_MOD=""
BG_PIDS=""
REF_PID=""
REC_PIDS=""

kill_pid() {
  local p="$1"
  [ -n "$p" ] || return 0
  kill "$p" 2>/dev/null || true
}

cleanup() {
  local p
  for p in $REF_PID $REC_PIDS $BG_PIDS; do kill_pid "$p"; done
  wait 2>/dev/null || true
  if [ -n "$EC_MOD" ]; then
    pactl unload-module "$EC_MOD" >/dev/null 2>&1 || true
    EC_MOD=""
  fi
  if [ -n "$NULL_MOD" ]; then
    pactl unload-module "$NULL_MOD" >/dev/null 2>&1 || true
    NULL_MOD=""
  fi
  if [ "$(pactl get-default-sink 2>/dev/null || true)" != "$PRE_SINK" ]; then
    pactl set-default-sink "$PRE_SINK" || true
  fi
  if [ "$(pactl get-default-source 2>/dev/null || true)" != "$PRE_SOURCE" ]; then
    pactl set-default-source "$PRE_SOURCE" || true
  fi
}
trap cleanup EXIT

wait_port() {
  local pattern="$1"
  for _ in $(seq 1 100); do
    local hit
    hit="$( { pw-link -o 2>/dev/null; pw-link -i 2>/dev/null; } | grep -E "$pattern" | head -1 || true)"
    if [ -n "$hit" ]; then printf '%s\n' "$hit"; return 0; fi
    sleep 0.05
  done
  return 1
}

link_partners() {
  local port="$1"
  pw-link -l | awk -v p="$port" '
    /^[[:space:]]*[|]<-/ {
      partner=$0; sub(/^[[:space:]]*[|]<-[[:space:]]*/, "", partner)
      if (owner == p) print partner
      else if (partner == p) print owner
      next
    }
    { owner=$0 }'
}

relink_in() {  # relink our recording stream input ports onto target source ports
  local stream_re="$1" source_prefix="$2" ch inp cur partner
  for ch in FL FR; do
    inp="$(wait_port "${stream_re}:input_${ch}([[:space:]]|$)")" || {
      echo "relink_in: no input port for $stream_re $ch" >&2; return 1; }
    while read -r cur; do
      [ -n "$cur" ] && pw-link -d "$cur" "$inp" 2>/dev/null || true
    done < <(link_partners "$inp")
    pw-link "${source_prefix}_${ch}" "$inp" || {
      echo "relink_in: pw-link ${source_prefix}_${ch} -> $inp failed" >&2; return 1; }
    partner="$(link_partners "$inp" | head -1)"
    if [ "$partner" != "${source_prefix}_${ch}" ]; then
      echo "relink_in: expected ${source_prefix}_${ch}, got '$partner'" >&2
      return 1
    fi
  done
}

relink_out() {  # relink our stream output ports onto target sink playback ports
  local stream_re="$1" sink_prefix="$2" ch outp cur
  for ch in FL FR; do
    outp="$(wait_port "${stream_re}:output_${ch}([[:space:]]|$)")" || {
      echo "relink: no output port for $stream_re $ch" >&2; return 1; }
    while read -r cur; do
      [ -n "$cur" ] && pw-link -d "$outp" "$cur" 2>/dev/null || true
    done < <(link_partners "$outp")
    pw-link "$outp" "${sink_prefix}_${ch}" || {
      echo "relink: pw-link $outp -> ${sink_prefix}_${ch} failed" >&2; return 1; }
    local partner
    partner="$(link_partners "$outp" | head -1)"
    if [ "$partner" != "${sink_prefix}_${ch}" ]; then
      echo "relink: expected ${sink_prefix}_${ch}, got '$partner'" >&2
      return 1
    fi
  done
}

# --- load transient null-sink + runtime echo-cancel module ------------------
NULL_MOD="$(pactl load-module module-null-sink sink_name=diis-poc-loop \
  sink_properties=node.description='DIIS POC loop sink')"
case "$NULL_MOD" in (*[!0-9]*|'') echo "bad null-sink module id: $NULL_MOD" >&2; exit 2;; esac
EC_MOD="$(pactl load-module module-echo-cancel \
  source_name=diis-poc-ec-source sink_name=diis-poc-ec-sink \
  source_master=diis-poc-loop.monitor sink_master=diis-poc-loop \
  aec_method=webrtc rate=48000 channels=2)"
case "$EC_MOD" in (*[!0-9]*|'') echo "bad echo-cancel module id: $EC_MOD" >&2; exit 2;; esac
echo "[poc] loaded null-sink=$NULL_MOD echo-cancel=$EC_MOD"
LOADED_EC_MOD="$EC_MOD"
sleep 0.4

if [ "$(pactl get-default-sink)" != "$PRE_SINK" ] || [ "$(pactl get-default-source)" != "$PRE_SOURCE" ]; then
  echo "default route changed by module load" >&2
  exit 1
fi

# Route the module's internal playback stream to our transient loop sink
# (WirePlumber 0.5.14 policy re-routes Playback streams to the default sink).
relink_out 'echo-cancel-playback' 'diis-poc-loop:playback'
# Verify the module capture stream is linked to our loop monitor source.
pw-link -l | grep -q 'diis-poc-loop:monitor_FL' || {
  echo "echo-cancel capture not linked to our loop monitor" >&2; exit 1; }

SMOKE_SKIP=""
if [ "$SMOKE" -eq 1 ]; then
  echo "[poc] smoke mode: load/unload snapshot assertions only"
  sleep 1.0
  SMOKE_SKIP=1
else
  # --- material generation --------------------------------------------------
  $PY "$ROOT/scripts/acceptance/aec_poc_signal.py" --out-dir "$OUT_DIR" \
    --ref-seconds "$REF_SECONDS" --noise-seconds "$NOISE_SECONDS" \
    --pilot-seconds 0.2 > "$OUT_DIR/logs/signal.log"

  # Baseline idle CPU/memory of PipeWire processes after module load.
  $PY "$ROOT/scripts/acceptance/aec_poc_proc.py" snapshot \
    --out "$OUT_DIR/proc/02_loaded_idle_start.json"
  sleep 2.0
  $PY "$ROOT/scripts/acceptance/aec_poc_proc.py" snapshot \
    --out "$OUT_DIR/proc/03_loaded_idle_end.json"
  $PY "$ROOT/scripts/acceptance/aec_poc_proc.py" delta \
    --before "$OUT_DIR/proc/02_loaded_idle_start.json" \
    --after "$OUT_DIR/proc/03_loaded_idle_end.json" \
    --out "$OUT_DIR/proc_idle.json" > "$OUT_DIR/logs/proc_idle.log"

  # Ambient noise floor into the loop sink (capture side only; not reference).
  ( sleep 0.5; while true; do cat "$OUT_DIR/noise.pcm"; done ) \
    | pacat --playback --device=diis-poc-loop --format=s16le --rate=48000 \
        --channels=2 --raw --client-name=diis-poc-noise \
        2> "$OUT_DIR/logs/noise.err" &
  BG_PIDS="$BG_PIDS $!"
  relink_out 'diis-poc-noise' 'diis-poc-loop:playback'

  # Raw (pre-AEC monitor) and cleaned (module source) recorders. `pw-cat`
  # writes a proper WAV that is flushed on stream teardown (parec lost buffered
  # tails on SIGTERM in this environment). `--target 0` starts unlinked so the
  # policy never touches the physical default source; we relink our own input
  # ports explicitly to the transient nodes.
  pw-cat --record --format=s16 --rate=48000 --channels=2 --target 0 \
    -P 'node.name=diis-poc-raw' "$OUT_DIR/raw.wav" \
    2> "$OUT_DIR/logs/raw.err" &
  REC_PIDS="$REC_PIDS $!"
  relink_in 'diis-poc-raw' 'diis-poc-loop:monitor'
  pw-cat --record --format=s16 --rate=48000 --channels=2 --target 0 \
    -P 'node.name=diis-poc-clean' "$OUT_DIR/clean_b.wav" \
    2> "$OUT_DIR/logs/clean_b.err" &
  REC_PIDS="$REC_PIDS $!"
  relink_in 'diis-poc-clean' 'diis-poc-ec-source:capture'
  sleep 0.4

  # Near-end pilot 1 (played directly into the loop sink; capture-only) used
  # to sample-align raw vs cleaned recordings.
  ( sleep 0.6; cat "$OUT_DIR/pilot.pcm" ) \
    | pacat --playback --device=diis-poc-loop --format=s16le --rate=48000 \
        --channels=2 --raw --client-name=diis-poc-pilot \
        2> "$OUT_DIR/logs/pilot1.err" &
  PILOT1_PID="$!"
  BG_PIDS="$BG_PIDS $PILOT1_PID"
  relink_out 'diis-poc-pilot' 'diis-poc-loop:playback'
  wait "$PILOT1_PID" || true
  BG_PIDS="${BG_PIDS// $PILOT1_PID/}"
  sleep 0.4

  # Build one contiguous reference timeline for loops > 1: restarting `cat`
  # per loop inside a pipe can leave a small underrun gap at each boundary and
  # break sample alignment with the tiled reference used by the analyzer.
  PLAY_REF="$OUT_DIR/ref.pcm"
  if [ "$LOOPS" -gt 1 ]; then
    PLAY_REF="$OUT_DIR/ref_play.pcm"
    : > "$PLAY_REF"
    for _ in $(seq 1 "$LOOPS"); do cat "$OUT_DIR/ref.pcm" >> "$PLAY_REF"; done
  fi
  # Probe CPU/memory around reference playback.
  $PY "$ROOT/scripts/acceptance/aec_poc_proc.py" snapshot \
    --out "$OUT_DIR/proc/04_play_start.json"
  ( sleep 0.5; cat "$PLAY_REF" ) \
    | pacat --playback --device=diis-poc-ec-sink --format=s16le --rate=48000 \
        --channels=2 --raw --client-name=diis-poc-play \
        2> "$OUT_DIR/logs/play.err" &
  REF_PID="$!"
  relink_out 'diis-poc-play' 'diis-poc-ec-sink:playback'
  wait "$REF_PID" || true
  REF_PID=""
  sleep 0.6  # audio tail drain after client-side write completes
  $PY "$ROOT/scripts/acceptance/aec_poc_proc.py" snapshot \
    --out "$OUT_DIR/proc/05_play_end.json"
  $PY "$ROOT/scripts/acceptance/aec_poc_proc.py" delta \
    --before "$OUT_DIR/proc/04_play_start.json" \
    --after "$OUT_DIR/proc/05_play_end.json" \
    --out "$OUT_DIR/proc_playback.json" > "$OUT_DIR/logs/proc_playback.log"
  $PY "$ROOT/scripts/acceptance/aec_poc_proc.py" delta \
    --before "$OUT_DIR/proc/01_pre_load.json" \
    --after "$OUT_DIR/proc/05_play_end.json" \
    --out "$OUT_DIR/proc_mem_load.json" > "$OUT_DIR/logs/proc_mem_load.log"

  sleep 0.4
  # Near-end pilot 2 after playback for alignment-drift check.
  ( sleep 0.5; cat "$OUT_DIR/pilot.pcm" ) \
    | pacat --playback --device=diis-poc-loop --format=s16le --rate=48000 \
        --channels=2 --raw --client-name=diis-poc-pilot2 \
        2> "$OUT_DIR/logs/pilot2.err" &
  PILOT2_PID="$!"
  BG_PIDS="$BG_PIDS $PILOT2_PID"
  relink_out 'diis-poc-pilot2' 'diis-poc-loop:playback'
  wait "$PILOT2_PID" || true
  BG_PIDS="${BG_PIDS// $PILOT2_PID/}"
  sleep 0.3

  # Stop recorders and noise loop.
  for p in $REC_PIDS $BG_PIDS; do kill_pid "$p"; done
  wait 2>/dev/null || true
  REC_PIDS=""
  BG_PIDS=""
fi

# --- explicit unload + post snapshot/diff -----------------------------------
pactl unload-module "$EC_MOD"
EC_MOD=""
sleep 0.3
pactl unload-module "$NULL_MOD"
NULL_MOD=""
sleep 0.3
if [ "$(pactl get-default-sink)" != "$PRE_SINK" ]; then
  pactl set-default-sink "$PRE_SINK" || true
fi
if [ "$(pactl get-default-source)" != "$PRE_SOURCE" ]; then
  pactl set-default-source "$PRE_SOURCE" || true
fi

$PY "$ROOT/scripts/acceptance/aec_poc_proc.py" snapshot \
  --out "$OUT_DIR/proc/06_post_unload.json"
$PY "$ROOT/scripts/acceptance/aec_poc_proc.py" delta \
  --before "$OUT_DIR/proc/01_pre_load.json" \
  --after "$OUT_DIR/proc/06_post_unload.json" \
  --out "$OUT_DIR/proc_post_unload.json" > "$OUT_DIR/logs/proc_post_unload.log"

$PY "$ROOT/scripts/acceptance/aec_poc_snapshot.py" snapshot \
  --out "$OUT_DIR/snapshots/post.json"
set +e
$PY "$ROOT/scripts/acceptance/aec_poc_snapshot.py" diff \
  --before "$OUT_DIR/snapshots/pre.json" \
  --after "$OUT_DIR/snapshots/post.json" \
  --out "$OUT_DIR/snapshot-diff.json"
SNAPSHOT_RC=$?
set -e

FINISHED_AT="$(date -u +%Y-%m-%dT%H:%M:%SZ)"
FINISHED_UNIX="$(date +%s)"
SERVER_INFO="$(pactl info 2>/dev/null | head -6 | tr '\n' ';' || true)"
GIT_HEAD="$(git -C "$ROOT" rev-parse HEAD 2>/dev/null || echo unknown)"
cat > "$OUT_DIR/run_meta.json" <<EOF
{
  "schema": "diis.aec-poc.run-meta.v1",
  "started_at_utc": "$STARTED_AT",
  "finished_at_utc": "$FINISHED_AT",
  "started_at_unix": $STARTED_UNIX,
  "finished_at_unix": $FINISHED_UNIX,
  "smoke": $([ "$SMOKE" -eq 1 ] && echo true || echo false),
  "ref_seconds": $REF_SECONDS,
  "loops": $LOOPS,
  "build_git_head": "$GIT_HEAD",
  "module_load": "pactl load-module module-echo-cancel (maps to PipeWire libpipewire-module-echo-cancel.so; avoids one-shot pw-cli client-local module teardown)",
  "module_id": "$LOADED_EC_MOD",
  "server_info": "$(printf '%s' "$SERVER_INFO" | sed 's/"/\\"/g')",
  "snapshot_diff_exit": $SNAPSHOT_RC
}
EOF

if [ "$SNAPSHOT_RC" -ne 0 ]; then
  echo "[poc] snapshot diff assertions FAILED (see $OUT_DIR/snapshot-diff.json)" >&2
  exit 1
fi

if [ "$SMOKE" -eq 1 ]; then
  echo "[poc] smoke OK out=$OUT_DIR"
  exit 0
fi

# --- offline alignment, route A/B probe replay and analysis ----------------
$PY "$ROOT/scripts/acceptance/aec_poc_prepare.py" \
  --dir "$OUT_DIR" --ref "$OUT_DIR/ref.pcm" --raw "$OUT_DIR/raw.wav" \
  --clean-b "$OUT_DIR/clean_b.wav" --loops "$LOOPS" \
  --delay-ms "$DELAY_MS" --tail-frames "$TAIL_FRAMES" \
  > "$OUT_DIR/logs/prepare.log"

"$PROBE" --mode apm --ref "$OUT_DIR/probe_ref.pcm" \
  --capture "$OUT_DIR/probe_capture_raw.pcm" \
  --cleaned-out "$OUT_DIR/clean_a.pcm" \
  --stats "$OUT_DIR/stats_route_a.json" \
  --min-near-end-ms 150
"$PROBE" --mode pw-probe --ref "$OUT_DIR/probe_ref.pcm" \
  --capture "$OUT_DIR/probe_capture_clean_b.pcm" \
  --stats "$OUT_DIR/stats_route_b.json" \
  --min-near-end-ms 150

ANALYZE_ARGS=(--dir "$OUT_DIR")
if [ -n "$CSV_OUT" ]; then ANALYZE_ARGS+=(--csv "$CSV_OUT"); fi
$PY "$ROOT/scripts/acceptance/aec_poc_analyze.py" "${ANALYZE_ARGS[@]}" \
  > "$OUT_DIR/logs/analyze.log"
if [ -n "$EVIDENCE_OUT" ]; then
  mkdir -p "$(dirname "$EVIDENCE_OUT")"
  cp "$OUT_DIR/aec_poc_summary.json" "$EVIDENCE_OUT"
fi
echo "[poc] done out=$OUT_DIR summary=$OUT_DIR/aec_poc_summary.json"
