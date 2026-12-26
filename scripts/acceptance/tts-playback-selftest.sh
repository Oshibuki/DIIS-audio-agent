#!/usr/bin/env bash
# P5-V7 (issue #62) target-machine playback self-test: diis_tts_playback_harness
# -> real PipeWire audio out, with Profile V discipline per ADR-017:
# default-route snapshot + trap restore, own transient artifacts only, never
# touch Source 61 / foreign null-sink (73) / system config, no sudo.
#
# NOT TEST-TTS-001..007: formal E4 runs belong to #63-65. This self-test
# proves the P5-V7 capability set on the live device:
#   burst/paced/switch/stop scenarios of real 48k/2ch frame playback through
#   the physical default Sink, waterline <= 200 frames, dropped == 0,
#   generation filter active, terminal explicit_stop recorded honestly.
# Audio CONTENT is verified numerically through a self-created null-sink
# (monitor tap + tone analysis): this machine's physical sink sits at ~2%
# user volume (a user setting we must not change), which attenuates anything
# measured at its monitor below the noise floor.
#
# Target-machine observation (documented in core/pipewire_playback_sink.cpp):
# WirePlumber 0.5.14's default policy re-routes every Playback-category
# stream to the default sink, ignoring target.object, node.target AND
# pw_stream_connect(remote_node=) — reproducible with `pw-play --target`.
# The sink still binds per the documented mechanisms (correct for compliant
# graphs); to aim one stream at the null-sink for the content check, this
# script relinks exactly OUR OWN stream ports with pw-link (disconnect the
# link our transient stream auto-created, link it to our own sink's ports).
# Other streams/links and all persisted settings are untouched.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

CLI="build/native-pw/audio-worker/diis_tts_playback_harness"
OUTDIR="evidence/tts/raw/p5-v7-playback"
PRE_SINK="$(pactl get-default-sink)"
PRE_SOURCE="$(pactl get-default-source)"
SNAP_BEFORE="$(mktemp)"
wpctl status > "$SNAP_BEFORE"
mkdir -p "$OUTDIR"
rm -f "$OUTDIR"/stats-*.json "$OUTDIR"/ledger-*.jsonl "$OUTDIR"/monitor-*.wav \
      "$OUTDIR"/selftest-summary.json

VSINK_MODULE=""
cleanup() {
  local now_sink now_source
  now_sink="$(pactl get-default-sink || true)"
  now_source="$(pactl get-default-source || true)"
  [ "$now_sink" = "$PRE_SINK" ] || pactl set-default-sink "$PRE_SINK" || true
  [ "$now_source" = "$PRE_SOURCE" ] || pactl set-default-source "$PRE_SOURCE" || true
  if [ -n "$VSINK_MODULE" ]; then
    pactl unload-module "$VSINK_MODULE" 2>/dev/null || true
  fi
  rm -f "$SNAP_BEFORE"
}
trap cleanup EXIT

command -v wpctl >/dev/null || { echo "need wpctl" >&2; exit 2; }
if [ ! -x "$CLI" ]; then
  echo "harness not built; run:" >&2
  echo "  cmake -S native -B build/native-pw -G Ninja -DDIIS_BUILD_PIPEWIRE_BACKEND=ON" >&2
  echo "  cmake --build build/native-pw" >&2
  exit 2
fi

SINK="$(pactl get-default-sink)"   # runtime query; node.name, never a numeric id
echo "physical target sink node.name: $SINK"
pw-top -b -n 1 > "$OUTDIR/pw-top-before.txt" 2>&1 || true
wpctl status > "$OUTDIR/wpctl-before.txt"

# Wait until a port whose line matches $1 (extended regex) shows up in the
# pw-link output-port list; prints its exact name (may contain spaces).
wait_port() {
  local pattern="$1"
  for _ in $(seq 1 60); do
    local hit
    hit="$( { pw-link -o 2>/dev/null; pw-link -i 2>/dev/null; } | grep -E "$pattern" | head -1 || true)"
    [ -n "$hit" ] && { printf '%s\n' "$hit"; return 0; }
    sleep 0.05
  done
  return 1
}

# pw-link -l is a tree: a top-level port line followed by "  |<- <partner>"
# lines. Print every port currently linked to <port> (whole names, spaces ok).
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

relink_playback() {  # relink OUR stream's output ports onto OUR sink's playback ports
  local stream_re="$1" sink="$2" ch outp inp cur
  for ch in FL FR; do
    outp="$(wait_port "${stream_re}:output_${ch}([[:space:]]|$)" 2>/dev/null || true)"
    [ -n "$outp" ] || { echo "relink: no $stream_re:output_$ch port" >&2; return 1; }
    inp="$sink:playback_$ch"
    # Remove every link our own output port already has (policy sent it to the
    # default sink; partner may be any playback port), then bind to ours.
    while read -r cur; do
      [ -n "$cur" ] && pw-link -d "$outp" "$cur" 2>/dev/null || true
    done < <(link_partners "$outp")
    pw-link "$outp" "$inp"
  done
}

relink_monitor() {  # relink OUR recorder's input ports onto OUR sink's monitor ports
  local stream_re="$1" sink="$2" ch inp outp cur
  for ch in FL FR; do
    inp="$(wait_port "${stream_re}:input_${ch}([[:space:]]|$)" 2>/dev/null || true)"
    [ -n "$inp" ] || { echo "relink: no $stream_re:input_$ch port" >&2; return 1; }
    outp="$sink:monitor_$ch"
    # Same for our recorder input: drop the policy's default-source link
    # entirely (otherwise the mic keeps contributing alongside the monitor).
    while read -r cur; do
      [ -n "$cur" ] && pw-link -d "$cur" "$inp" 2>/dev/null || true
    done < <(link_partners "$inp")
    pw-link "$outp" "$inp"
  done
}

run_scenario() {  # scenario feed target extra...
  local scenario="$1" feed="$2" target="$3"; shift 3
  echo "== scenario: $scenario (node.name=$target)"
  .venv/bin/python scripts/acceptance/tts_playback_feed.py \
    --scenario "$feed" --seconds 4 \
    | "$CLI" --node "$target" --stats "$OUTDIR/stats-$scenario.json" \
        --ledger "$OUTDIR/ledger-$scenario.jsonl" --scenario "$scenario" \
        --max-seconds 30 "$@" &
  local harness_pid=$!
  if [ "$scenario" = "nullsink" ]; then
    # Move only our own stream to our own null-sink, then tap its monitor.
    relink_playback 'diis[-_]tts[-_]playback[-_]harness' diis-p5v7-sink
    pw-record --rate 48000 --channels 2 --format s16 \
      "$OUTDIR/monitor-$scenario.wav" --target diis-p5v7-sink.monitor &
    local rec_pid=$!
    relink_monitor 'pw-record' diis-p5v7-sink
    sleep 1.5
  else
    local rec_pid=""
    sleep 2.5
  fi
  pw-top -b -n 1 > "$OUTDIR/pw-top-during-$scenario.txt" 2>&1 || true
  wpctl status > "$OUTDIR/wpctl-during-$scenario.txt"
  wait "$harness_pid" || true
  if [ -n "$rec_pid" ]; then
    sleep 0.5
    kill "$rec_pid" 2>/dev/null || true
    wait "$rec_pid" 2>/dev/null || true
  fi
}

# 1) Content proof through a self-owned null-sink at unity volume.
VSINK_MODULE="$(pactl load-module module-null-sink sink_name=diis-p5v7-sink \
  sink_properties=node.description='DIIS P5-V7 playback self-test sink')"
run_scenario nullsink burst diis-p5v7-sink
pactl unload-module "$VSINK_MODULE"; VSINK_MODULE=""

# 2) Real physical-speaker scenarios (runtime-queried default sink).
run_scenario burst burst "$SINK"
run_scenario paced paced "$SINK"
run_scenario switch switch "$SINK"
run_scenario stop burst "$SINK" --explicit-stop-on-eof

wpctl status > "$OUTDIR/wpctl-after.txt"
pw-top -b -n 1 > "$OUTDIR/pw-top-after.txt" 2>&1 || true
POST_SINK="$(pactl get-default-sink)"
POST_SOURCE="$(pactl get-default-source)"

.venv/bin/python scripts/acceptance/tts_playback_verify.py \
  --dir "$OUTDIR" --sink "$SINK" \
  --pre-sink "$PRE_SINK" --post-sink "$POST_SINK" \
  --pre-source "$PRE_SOURCE" --post-source "$POST_SOURCE"

RESIDUAL="$(pw-cli ls Node 2>/dev/null | grep -c 'diis-tts-playback\|diis-p5v7' || true)"
echo "residual self-test nodes: $RESIDUAL"
[ "$RESIDUAL" = "0" ] || { echo "FAIL: own nodes leaked" >&2; exit 1; }
[ "$POST_SINK" = "$PRE_SINK" ] || { echo "FAIL: default sink drifted" >&2; exit 1; }
echo "P5-V7 playback self-test done; evidence in $OUTDIR"
