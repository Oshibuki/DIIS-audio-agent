#!/usr/bin/env python3
"""Trim committed E3 simulation summary JSONs (DEC-P6-013/014, E3 only).

Large per-trial / per-cell / per-segment `checks` arrays stay with the raw
artifacts on persistent disk. The committed summary keeps all scalar fields and
replaces each `checks` array with:

    checks_summary: {total, passed, failed}
    failed_checks:  [names of failed checks]

It also backfills the top-level `isolation_ok` / `runner_exit` fields from the
embedded `governance` snapshot when absent (brg-e4-sim.sh writes them for new
runs; this script makes historical summaries consistent).

Usage:
    .venv/bin/python scripts/acceptance/brg_e4_trim_sim.py evidence/p6/sim-*.json
"""
import json
import sys
from pathlib import Path


def _failed_check_names(checks):
    return [
        str(check.get("name"))
        for check in checks
        if not (isinstance(check, dict) and check.get("ok") is True)
    ]


def trim_summary(value):
    """Recursively replace `checks` arrays with summary + failed names."""
    if isinstance(value, list):
        return [trim_summary(item) for item in value]
    if not isinstance(value, dict):
        return value
    has_checks = isinstance(value.get("checks"), list)
    checks = value.get("checks") if has_checks else []
    failed_names = _failed_check_names(checks) if has_checks else []
    trimmed = {}
    for key, item in value.items():
        if key == "checks" and has_checks:
            total = len(checks)
            trimmed["checks_summary"] = {
                "total": total,
                "passed": total - len(failed_names),
                "failed": len(failed_names),
            }
            if "failed_checks" not in value:
                trimmed["failed_checks"] = failed_names
        elif key == "failed_checks" and has_checks:
            trimmed[key] = failed_names
        else:
            trimmed[key] = trim_summary(item)
    return trimmed


def governance_isolation_ok(governance):
    gov = governance if isinstance(governance, dict) else {}

    def flag(name):
        return gov.get(name) is True

    def zero(name):
        return gov.get(name) == 0

    return (
        flag("default_sink_unchanged")
        and flag("default_source_unchanged")
        and flag("device_volumes_unchanged")
        and flag("foreign_modules_unchanged")
        and zero("residual_own_modules")
        and zero("residual_sim_nodes")
        and zero("residual_harness_procs")
    )


def ensure_governance_flags(summary):
    if not isinstance(summary, dict):
        return summary
    gov = summary.get("governance")
    if not isinstance(gov, dict):
        return summary
    if "isolation_ok" not in summary:
        summary["isolation_ok"] = governance_isolation_ok(gov)
    if "runner_exit" not in summary:
        summary["runner_exit"] = (
            0 if summary.get("isolation_ok") is True and gov.get("driver_rc") == 0 else 1
        )
    return summary


def trim_file(path):
    target = Path(path)
    data = json.loads(target.read_text(encoding="utf-8"))
    trimmed = ensure_governance_flags(trim_summary(data))
    target.write_text(
        json.dumps(trimmed, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return trimmed


def main(argv=None):
    paths = [Path(arg) for arg in (sys.argv[1:] if argv is None else argv)]
    if not paths:
        print("usage: brg_e4_trim_sim.py <sim-summary.json> [...]", file=sys.stderr)
        return 2
    for path in paths:
        trim_file(path)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
