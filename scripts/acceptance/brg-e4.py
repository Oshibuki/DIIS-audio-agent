#!/usr/bin/env python3
"""P6-V8 (#77) barge-in E4 analyzer/verdict CLI.

Reads the raw driver JSON produced by scripts/acceptance/brg-e4-driver.ts plus
the per-trial artifacts under --raw-dir, independently recomputes the external
loopback silence point and ledger checks, writes the committed summary JSON and
exits 0 only when the formal verdict is PASS (smoke always exits 0).

  .venv/bin/python scripts/acceptance/brg-e4.py --case 007-008 \
      --driver-json <raw>/EV-BRG-007-008-driver.json --raw-dir <raw> \
      --freeze evidence/p6/brg-e4-freeze.json \
      --summary-out evidence/p6/raw/brg-e4/.../EV-BRG-007-008-summary.json
"""
import argparse
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import brg_e4_lib as lib  # noqa: E402


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--case", choices=["003", "007-008", "smoke"], required=True)
    ap.add_argument("--driver-json", type=Path, required=True)
    ap.add_argument("--raw-dir", type=Path, required=True)
    ap.add_argument("--freeze", type=Path, default=None)
    ap.add_argument("--summary-out", type=Path, default=None)
    args = ap.parse_args(argv)

    freeze = lib.load_freeze(args.freeze)
    driver = lib.load_json(args.driver_json)
    if args.case == "003":
        summary = lib.evaluate_003(driver, freeze, args.raw_dir)
    elif args.case == "007-008":
        summary = lib.evaluate_007_008(driver, freeze, args.raw_dir, smoke=False)
    else:
        summary = lib.evaluate_smoke(driver, freeze, args.raw_dir)

    if args.summary_out is not None:
        args.summary_out.parent.mkdir(parents=True, exist_ok=True)
        args.summary_out.write_text(
            json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    if args.case == "003":
        print(f"TEST-BRG-003: sessions={len(summary['sessions'])} "
              f"interruptions={summary['interruptions_per_session']} "
              f"auto_interrupts={summary['auto_interrupts']} verdict={summary['verdict']}")
        for s in summary["sessions"]:
            print(f"  entry={s.get('entry')} windows={s.get('windows_expected')} "
                  f"stimulus_detected={s.get('stimulus_windows_detected')} "
                  f"gate_ok={s.get('gate_windows_ok')} "
                  f"silence_ms={s.get('explicit_stop_silence_latency_ms')} ok={s.get('ok')}")
    elif args.case == "007-008":
        acc = summary["stop_accepted_latency_ms"]
        sil = summary["physical_silence_latency_ms"]
        print(f"TEST-BRG-007: n={summary['n_trials']} p50={acc['p50']}ms p95={acc['p95']}ms "
              f"threshold={summary['thresholds']['BRG-007']['p95_ms_max']}ms")
        print(f"TEST-BRG-008: n={summary['n_trials']} p50={sil['p50']}ms p95={sil['p95']}ms "
              f"threshold={summary['thresholds']['BRG-008']['p95_ms_max']}ms")
        print(f"per-level={summary['per_level_counts']} verdict={summary['verdict']}")
    else:
        print(f"smoke: n={len(summary['trials'])} margin={summary['margin']} verdict={summary['verdict']}")

    failed = [c for c in summary.get("checks", []) if not c["ok"]]
    if failed:
        for c in failed:
            print(f"FAIL {c['name']} {c.get('detail', '')}".rstrip())
    print("TOTAL_FAIL", len(failed))
    if args.case == "smoke":
        return 0
    return 0 if summary.get("verdict") == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
