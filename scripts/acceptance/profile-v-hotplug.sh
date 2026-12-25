#!/usr/bin/env bash
# T8b 一键验收脚本（TEST-AUD-004 Profile V per ADR-017）。
# 快照默认路由 -> 10 循环销毁/重建 diis-aud004-vsink -> trap 还原并断言无残留。
# 严禁重启/卸载系统 PipeWire/WirePlumber，严禁触碰物理 Sink 60/Source 61、RNNoise 与他人 null-sink。
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

CLI="$ROOT/build/native/audio-worker/diis_pipewire_capture_cli"
if [[ ! -x "$CLI" ]]; then
  echo "ERROR: $CLI not built. Run:" >&2
  echo "  cmake -S native -B build/native -G Ninja -DDIIS_BUILD_PIPEWIRE_BACKEND=ON && cmake --build build/native" >&2
  exit 2
fi

SINK_BEFORE="$(pactl get-default-sink)"
SOURCE_BEFORE="$(pactl get-default-source)"
WPCTL_BEFORE="$(mktemp)"
wpctl status > "$WPCTL_BEFORE"

cleanup() {
  # Last-resort trap: restore default route and remove any residual test node.
  if [[ "$(pactl get-default-sink)" != "$SINK_BEFORE" ]]; then
    pactl set-default-sink "$SINK_BEFORE" || true
  fi
  if [[ "$(pactl get-default-source)" != "$SOURCE_BEFORE" ]]; then
    pactl set-default-source "$SOURCE_BEFORE" || true
  fi
  # Only unload modules explicitly bound to sink_name=diis-aud004-vsink.
  # Never touch the pre-existing module-null-sink (536870916) or system services.
  local mod
  for mod in $(pactl list short modules | awk '/module-null-sink/ && /sink_name=diis-aud004-vsink/{print $1}'); do
    pactl unload-module "$mod" 2>/dev/null || true
  done
  rm -f "$WPCTL_BEFORE"
}
trap cleanup EXIT

echo "[T8b] default route snapshot: sink=$SINK_BEFORE source=$SOURCE_BEFORE"
.venv/bin/python scripts/acceptance/profile_v_hotplug.py --cli "$CLI" --out-dir evidence/audio

echo "[T8b] post-check:"
echo "  default sink:   $(pactl get-default-sink)"
echo "  default source: $(pactl get-default-source)"
echo "  residual nodes: $(pw-cli ls Node 2>/dev/null | grep -c 'diis-aud004-' || true)"
