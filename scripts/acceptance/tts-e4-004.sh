#!/usr/bin/env bash
# TEST-TTS-004 (E4, issue #64 / P5-V9): submitted/consumed frontier run with
# continuous native sampling. Real LtVox segments play through
# diis_tts_playback_harness to the physical default sink while the harness
# FrontierMonitor samples (~5 ms cadence) and exports every (submitted,
# consumed) pair to a --frontier-log JSONL. Verdict re-checks consumed <=
# submitted, monotonic non-regression, and that the per-frame output ledger
# never crosses the staged (submitted) boundary; violations must be 0.
# Usage: scripts/acceptance/tts-e4-004.sh [--out-dir DIR]
# Smoke runs pass --out-dir build/... (never the evidence dir).
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/tts-e4-preflight.sh"

OUT="evidence/tts/raw/p5-v9-e4"
EXTRA=()
while [ $# -gt 0 ]; do
  case "$1" in
    --out-dir) OUT="$2"; shift 2;;
    *) EXTRA+=("$1"); shift;;
  esac
done
mkdir -p "$OUT"

e4_preflight "$OUT" >/dev/null
cp "$OUT/preflight.txt" "$OUT/preflight-004.txt"
e4_snapshot_route "$OUT" route-before-004
e4_install_route_trap "$OUT" route-before-004

e4_run_driver "$OUT" EV-TTS-006 004 scripts/acceptance/tts-e4-driver.ts \
  -- --test 004 ${EXTRA[@]+"${EXTRA[@]}"}
echo "TEST-TTS-004 run complete; artifacts under $OUT"
