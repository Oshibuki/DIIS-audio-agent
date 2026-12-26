#!/usr/bin/env bash
# P5-V8/V9 (issues #63/#64) shared E4 preflight/self-check library, sourced by
# tts-e4-001.sh / tts-e4-002.sh / tts-e4-004.sh / tts-e4-006.sh.
# Encodes the docs/21 §运行隔离 checklist and
# ADR-017 Profile V route discipline (snapshot + trap restore, runtime-queried
# node.name only, never touch Sink 60 persisted config / Source 61 / foreign
# null-sink 73, no sudo). No /home literals: upstream paths resolve via $HOME
# globs or env overrides (validate.py scripts-scan rule).
set -euo pipefail

E4_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$E4_ROOT"

: "${DIIS_E4_BUILD:=build/native-ltvox}"
SERVICE_BIN="$DIIS_E4_BUILD/services/tts-ltvox/diis-tts-ltvox-service"
HARNESS_BIN="$DIIS_E4_BUILD/audio-worker/diis_tts_playback_harness"
LTVOX_PIN=811d669b07eebcf96c9ad2b72fa022823eeef1c5

e4_model_dir() {
  if [ -n "${LTVOX_MODEL_DIR:-}" ]; then
    printf '%s' "$LTVOX_MODEL_DIR"
    return
  fi
  local hits=( "${HOME}"/WorkBuddy/spaces/*/ltvox-personal-voice/source/ltvox-esp32c3 )
  if [ -d "${hits[0]:-}/models" ]; then
    printf '%s/models' "${hits[0]}"
    return
  fi
  echo "LtVox model dir not found; set LTVOX_MODEL_DIR (or LTVOX_UPSTREAM_DIR)" >&2
  return 3
}

e4_upstream_dir() {
  if [ -n "${LTVOX_UPSTREAM_DIR:-}" ]; then
    printf '%s' "$LTVOX_UPSTREAM_DIR"
    return
  fi
  local hits=( "${HOME}"/WorkBuddy/spaces/*/ltvox-personal-voice/source/ltvox-esp32c3 )
  [ -d "${hits[0]:-}/.git" ] || return 3
  printf '%s' "${hits[0]}"
}

e4_preflight() {  # e4_preflight <raw-dir>
  local raw="$1"
  mkdir -p "$raw"
  {
    echo "== E4 preflight $(date -Is) =="
    echo "host: $(uname -srm)  uptime: $(uptime -p 2>/dev/null || uptime)"
    node --version
    echo "build: $DIIS_E4_BUILD"
  } > "$raw/preflight.txt"

  command -v node >/dev/null || { echo "node missing" >&2; return 2; }
  local nv; nv="$(node -p 'process.versions.node.split(".")[0]')"
  [ "$nv" -ge 22 ] || { echo "node >= 22 required (got $nv)" >&2; return 2; }
  command -v wpctl >/dev/null && command -v pactl >/dev/null || { echo "need wpctl+pactl (PipeWire session)" >&2; return 2; }
  wpctl status >/dev/null 2>&1 || { echo "PipeWire user instance not reachable" >&2; return 2; }
  [ -x "$SERVICE_BIN" ] || { echo "missing $SERVICE_BIN (configure+build with MODEL_SERVICES+LTVOX+PIPEWIRE ON)" >&2; return 2; }
  [ -x "$HARNESS_BIN" ] || { echo "missing $HARNESS_BIN" >&2; return 2; }
  local up; up="$(e4_upstream_dir || true)"
  if [ -n "$up" ]; then
    local head; head="$(GIT_OPTIONAL_LOCKS=0 git -C "$up" rev-parse HEAD 2>/dev/null || echo unknown)"
    echo "upstream HEAD: $head (pin $LTVOX_PIN)" >> "$raw/preflight.txt"
    [ "$head" = "$LTVOX_PIN" ] || { echo "upstream HEAD != pin $LTVOX_PIN" >&2; return 2; }
  fi
  local md; md="$(e4_model_dir)" || return 2
  [ -f "$md/u16/acoustic.shared" ] && [ -f "$md/speech16.lex" ] || { echo "model blobs incomplete under $md" >&2; return 2; }
  echo "model dir: <masked> blobs OK" >> "$raw/preflight.txt"

  # Serial-run discipline (docs/21 §运行隔离): no concurrent audio/eval procs.
  local concurrent
  concurrent="$(pgrep -af "diis.tts.playback.harness|diis_tts_playback_harness|diis-tts-ltvox|tts-eval" | grep -v "e4-00" || true)"
  if [ -n "$concurrent" ]; then
    { echo "FAIL: concurrent audio/eval processes:"; echo "$concurrent"; } | tee -a "$raw/preflight.txt" >&2
    return 2
  fi
  echo "concurrent audio/eval procs: 0" >> "$raw/preflight.txt"

  # 1 s load snapshot (+ RSS of any pipe/wireplumber daemons for reference).
  {
    echo "== 1s load snapshot =="
    for _ in 1 2 3 4 5; do cat /proc/loadavg; sleep 0.2; done
    free -m | head -2
  } >> "$raw/preflight.txt"

  # Device volume note (user setting; never modified by this run).
  local vol
  vol="$(wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null || true)"
  [ -n "$vol" ] && echo "default sink volume (read-only observe): $vol" >> "$raw/preflight.txt"
  echo "preflight OK"
}

e4_snapshot_route() {  # e4_snapshot_route <raw-dir> <prefix>
  local raw="$1" prefix="$2"
  pactl get-default-sink  > "$raw/${prefix}-default-sink.txt"
  pactl get-default-source > "$raw/${prefix}-default-source.txt"
  wpctl status > "$raw/${prefix}-wpctl.txt"
  pw-cli ls Node 2>/dev/null | grep -c 'diis-tts-playback' > "$raw/${prefix}-harness-nodes.txt" || echo 0 > "$raw/${prefix}-harness-nodes.txt"
}

e4_install_route_trap() {  # e4_install_route_trap <raw-dir> [prefix]
  local raw="$1" prefix="${2:-route-before}"
  # Trap runs after this function returns, so the snapshot values must live in
  # globals (dynamic scope would drop the locals).
  E4_RAW="$raw"
  E4_PREFIX="$prefix"
  E4_PRE_SINK="$(cat "$raw/$prefix-default-sink.txt")"
  E4_PRE_SOURCE="$(cat "$raw/$prefix-default-source.txt")"
  e4_cleanup_hook() {
    local post_sink post_source
    post_sink="$(pactl get-default-sink 2>/dev/null || echo unknown)"
    post_source="$(pactl get-default-source 2>/dev/null || echo unknown)"
    if [ "$post_sink" != "$E4_PRE_SINK" ] && [ "$post_sink" != "unknown" ]; then
      pactl set-default-sink "$E4_PRE_SINK" || true
      echo "route trap: restored default sink to snapshot" >&2
    fi
    if [ "$post_source" != "$E4_PRE_SOURCE" ] && [ "$post_source" != "unknown" ] && [ "$post_sink" != "unknown" ]; then
      pactl set-default-source "$E4_PRE_SOURCE" || true
      echo "route trap: restored default source to snapshot" >&2
    fi
    local residual
    residual="$(pw-cli ls Node 2>/dev/null | grep -c 'diis-tts-playback' || true)"
    echo "residual harness nodes after run: ${residual:-0}"
    local now_sink now_source
    now_sink="$(pactl get-default-sink 2>/dev/null || echo unknown)"
    now_source="$(pactl get-default-source 2>/dev/null || echo unknown)"
    {
      echo "== route-after $(date -Is) =="
      echo "default-sink: $now_sink (unchanged: $([ "$now_sink" = "$E4_PRE_SINK" ] && echo yes || echo NO))"
      echo "default-source: $now_source (unchanged: $([ "$now_source" = "$E4_PRE_SOURCE" ] && echo yes || echo NO))"
      echo "residual self-created harness nodes: ${residual:-0}"
    } > "$E4_RAW/${E4_PREFIX%-before}-after.txt"
    [ "$now_sink" = "$E4_PRE_SINK" ] || { echo "FAIL: default sink drifted" >&2; }
  }
  trap 'e4_cleanup_hook' EXIT
}
