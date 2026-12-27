#!/usr/bin/env python3
"""P6-V8/V10 (#77/#79) barge-in E4 analyzer/verdict CLI.

Reads the raw driver JSON produced by scripts/acceptance/brg-e4-driver.ts plus
the per-trial artifacts under --raw-dir, independently recomputes the external
loopback silence point, speech-stimulus acoustic onset, ledger identity and
threshold verdicts, writes the committed summary JSON and exits 0 only when
001/002/003/007-008 PASS or 009/010 report completion checks pass (smoke always
exits 0).

  .venv/bin/python scripts/acceptance/brg-e4.py --case 007-008 \
      --driver-json <raw>/EV-BRG-007-008-driver.json --raw-dir <raw> \
      --freeze evidence/p6/brg-e4-freeze.json \
      --summary-out evidence/p6/raw/brg-e4/.../EV-BRG-007-008-summary.json
"""
import argparse
import copy
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import brg_e4_lib as lib  # noqa: E402
import brg_e4_sim_lib as simlib  # noqa: E402


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--case",
                    choices=["001", "002", "003", "007-008", "009", "010", "smoke"],
                    required=True)
    ap.add_argument("--driver-json", type=Path, required=True)
    ap.add_argument("--raw-dir", type=Path, required=True)
    ap.add_argument("--freeze", type=Path, default=None)
    ap.add_argument("--summary-out", type=Path, default=None)
    ap.add_argument(
        "--simulation", action="store_true",
        help="E3 software-simulation branch (DEC-P6-013): relabel summary as E3-sim; "
             "never an E4 PASS claim; formal E4 path unchanged",
    )
    args = ap.parse_args(argv)

    freeze = lib.load_freeze(args.freeze)
    formal_path = (Path(__file__).resolve().parents[2]
                   / "evidence" / "p6" / "brg-e4-freeze.json")
    formal_freeze = lib.load_freeze(formal_path) if formal_path.is_file() else None
    if args.simulation and formal_freeze is not None:
        # Inherit the formal v10 freeze unchanged (DEC-P6-008/009/010); lib's
        # DEFAULT_FREEZE carries a hollow v10 placeholder, so always replace it
        # rather than falling back to defaults. The sim freeze cannot widen
        # thresholds or sample sizes.
        freeze["v10"] = copy.deepcopy(formal_freeze["v10"])
    driver = lib.load_json(args.driver_json)
    driver_simulation = (driver.get("simulation") is True
                         or driver.get("takes_manifest_kind") == "simulation")
    if not args.simulation and driver_simulation:
        print("REFUSE: driver is marked software-simulation (E3-sim); pass --simulation "
              "to analyze it as E3 simulation (formal E4 analysis is forbidden)",
              file=sys.stderr)
        return 2
    if args.simulation and not driver_simulation:
        print("REFUSE: --simulation requires a simulation driver "
              "(simulation=true or takes_manifest_kind=simulation)",
              file=sys.stderr)
        return 2
    if args.case == "001":
        summary = lib.evaluate_001(driver, freeze, args.raw_dir, simulation=args.simulation)
    elif args.case == "002":
        summary = lib.evaluate_002(driver, freeze, args.raw_dir, simulation=args.simulation)
    elif args.case == "003":
        summary = lib.evaluate_003(driver, freeze, args.raw_dir)
    elif args.case == "007-008":
        summary = lib.evaluate_007_008(driver, freeze, args.raw_dir, smoke=False)
    elif args.case == "009":
        summary = lib.evaluate_009(driver, freeze, args.raw_dir, simulation=args.simulation)
    elif args.case == "010":
        summary = lib.evaluate_010(driver, freeze, args.raw_dir, simulation=args.simulation)
    else:
        summary = lib.evaluate_smoke(driver, freeze, args.raw_dir)

    if args.simulation:
        summary = simlib.adapt_simulation_summary(summary, freeze, args.case, formal_freeze)

    if args.summary_out is not None:
        args.summary_out.parent.mkdir(parents=True, exist_ok=True)
        args.summary_out.write_text(
            json.dumps(summary, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    if args.case == "001":
        print(f"TEST-BRG-001: rounds={len(summary['rounds'])} "
              f"interruptions={summary['totals']['total_interruptions']} "
              f"seconds={summary['totals']['total_active_seconds']} verdict={summary['verdict']}")
        for r in summary["rounds"]:
            print(f"  round={r['round']} active={r['active_seconds']}s "
                  f"interruptions={r['interruptions']} "
                  f"rate10min={r['interrupts_per_10min']} ok={r['ok']}")
    elif args.case == "002":
        lat = summary["detection_latency_ms"]
        print(f"TEST-BRG-002: n={summary['n_trials']} missed={summary['missed']} "
              f"miss_rate={summary['miss_rate']} p50={lat['p50']}ms p95={lat['p95']}ms "
              f"verdict={summary['verdict']}")
    elif args.case == "003":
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
    elif args.case == "009":
        print(f"TEST-BRG-009: hours={summary['playback_hours']} interrupts={summary['total_interrupts']} "
              f"per_hour={summary['interrupts_per_hour']} loop_rounds={summary['loop_rounds']} "
              f"verdict={summary['verdict']}")
        for b in summary["bins"]:
            print(f"  bin={b['bin']} {b['from_seconds']}-{b['to_seconds']}s "
                  f"interrupts={b['interrupts']} segments={b['playback_segments']} "
                  f"clips={b['interference_clips']} loops={b['interference_loop_rounds_completed']}")
    elif args.case == "010":
        print(f"TEST-BRG-010: cells={summary['total_cells']} missed={summary['missed']} "
              f"miss_rate={summary['miss_rate']} verdict={summary['verdict']}")
    else:
        print(f"smoke: n={len(summary['trials'])} margin={summary['margin']} verdict={summary['verdict']}")

    failed = [c for c in summary.get("checks", []) if not c["ok"]]
    if failed:
        for c in failed:
            print(f"FAIL {c['name']} {c.get('detail', '')}".rstrip())
    print("TOTAL_FAIL", len(failed))
    if args.case == "smoke":
        return 0 if summary.get("verdict") in ("INFO", "SIM_INFO") else 1
    if args.simulation:
        return 0 if summary.get("verdict") == "SIM_PASS" else 1
    if args.case in ("009", "010"):
        return 0 if summary.get("report_complete") else 1
    return 0 if summary.get("verdict") == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
