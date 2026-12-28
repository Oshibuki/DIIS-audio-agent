#!/usr/bin/env python3
"""TEST-TTS-007 (E4, issue #65 / P5-V10) verdict: dual-instance segment-boundary
switch through one PipeWire output.

Machine judgement is anchored on the harness per-frame pw_stream output ledger,
booked at the DEVICE WRITE-OUT instant (issue-55 §E4 / docs/20 §007 重叠样本度量
/ docs/21 切换重叠样本数; P0-1 fix round):

  overlap_samples = wall-clock intersection of the old-gen and new-gen
                    write-out windows  [first wts_ns, last wts_ns]  of each
                    generation, converted to device samples at 48 kHz  ==  0

Each ledger row carries `wts_ns` (the sink's steady clock when the frame's
last byte entered the pw_stream buffer) plus `start`/`end` on the *write*
cursor (frames only popped-and-discarded as stale never occupy positions).
A leaked old-generation write after the switch would put old-gen rows inside
the new-gen write window and is caught by BOTH the window intersection and
the per-row stale-written check — unlike the pre-fix ledger, whose submit-
side sample intervals made overlap zero by construction.

plus the old-generation zero-output cross-check (every submitted frame is
either emitted on the ledger, counted discarded_stale, or absent because the
ring fully drained), generation bump accounting, and the process-isolation /
leak assertions captured by the driver. The listening item stays a manual
re-check slot (user volume ~5%); this script never asserts it.

Usage:
  tts-e4-007-stats.py --test 007 --driver-json F --out F [--driver-rc N]
"""
from __future__ import annotations

import argparse
import json
import sys
from datetime import datetime
from pathlib import Path


def load_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def read_jsonl(path: Path) -> list[dict]:
    if not path.is_file():
        return []
    return [json.loads(l) for l in path.read_text(encoding="utf-8").splitlines() if l.strip()]


# Physical device rate of the harness pw_stream (S16LE/2ch/48k, docs/20).
DEVICE_RATE = 48000


def window(rows: list[dict]) -> tuple[int, int] | None:
    """Write-clock span [first wts_ns, last wts_ns] of one generation."""
    if not rows:
        return None
    w = [r["wts_ns"] for r in rows]
    return min(w), max(w)


def overlap_samples(rows_old: list[dict], rows_new: list[dict]) -> int:
    """Old/new write-out wall-clock window intersection in device samples."""
    wo, wn = window(rows_old), window(rows_new)
    if wo is None or wn is None:
        return 0
    lo = max(wo[0], wn[0])
    hi = min(wo[1], wn[1])
    return max(0, hi - lo) * DEVICE_RATE // 10**9


def stale_written_samples(rows_old: list[dict], rows_new: list[dict]) -> int:
    """Samples of the old generation written at/after the first new-gen write
    (per-row physical evidence of overlap, independent of the window test)."""
    wn = window(rows_new)
    if wn is None:
        return sum(r["end"] - r["start"] for r in rows_old)
    return sum(r["end"] - r["start"] for r in rows_old if r["wts_ns"] >= wn[0])


def check_phase(phase: dict, out_dir: Path) -> dict:
    name = phase.get("phase", "?")
    checks: dict[str, bool] = {}
    detail: dict[str, object] = {"phase": name, "injection": phase.get("injection")}
    if "driver_error" in phase:
        return {"phase": name, "checks": {"phase_ran": False},
                "failed_checks": ["phase_ran"], "driver_error": phase["driver_error"]}

    hs = phase.get("harness_stats", {})
    led = read_jsonl(out_dir / str(phase.get("ledger_file", "")))
    rows_old = [r for r in led if r["gen"] == 1]
    rows_new = [r for r in led if r["gen"] == 2]
    has_wts = all("wts_ns" in r for r in led)
    ov = overlap_samples(rows_old, rows_new) if has_wts else -1
    stale_written = stale_written_samples(rows_old, rows_new) if has_wts else -1

    # Write-cursor geometry: rows are booked in write order, so the device
    # write cursor is dense (discarded stale frames occupy NO positions and
    # zero-fill has no row). Any regression or gap would mean the ledger is
    # no longer the honest write-out record.
    regress = 0
    gap_total = 0
    for prev, cur in zip(led, led[1:]):
        if cur["start"] < prev["end"]:
            regress += 1
        gap_total += max(0, cur["start"] - prev["end"])
    ledger_total = sum(r["end"] - r["start"] for r in led)
    # old-gen contiguity: no gen-1 row after the first gen-2 row appeared
    first_new = next((i for i, r in enumerate(led) if r["gen"] == 2), None)
    stale_after_switch = (
        sum(1 for i, r in enumerate(led) if r["gen"] == 1 and first_new is not None and i > first_new)
        if first_new is not None
        else len(rows_old)
    )
    # discarded-count cross-check: with a fully drained ring every submitted
    # frame is emitted-ledger or stale-discarded, none may vanish.
    gen2_submitted = len(rows_new)  # gen-2 never goes stale within one bump
    gen1_submitted = int(hs.get("submitted_frames", -1)) - gen2_submitted
    discarded_expected = gen1_submitted - len(rows_old)

    b_segs = phase.get("segments_b", [])
    b_audio_bytes = sum(s.get("audio_bytes", 0) for s in b_segs)
    b_out_samples = sum(r["end"] - r["start"] for r in rows_new)
    b_done = sum(1 for s in b_segs if s.get("segment_done_t_ms") is not None)
    a_segs = phase.get("segments_a", [])
    a_done = sum(1 for s in a_segs if s.get("segment_done_t_ms") is not None)

    checks.update({
        f"{name}:ledger_rows_have_write_clock": has_wts,
        f"{name}:overlap_samples==0": ov == 0,
        f"{name}:stale_written_samples_after_switch==0": stale_written == 0,
        f"{name}:generation_bumped_once": hs.get("generation_bumps") == 1,
        f"{name}:old_gen_zero_output_after_switch": stale_after_switch == 0 and bool(rows_new),
        f"{name}:stale_frames_discarded": (hs.get("discarded_stale_frames") or 0) >= 1,
        f"{name}:late_old_chunks_rejected": (hs.get("stale_chunks") or 0) >= 1,
        f"{name}:discarded_count_matches_ledger": hs.get("discarded_stale_frames") == discarded_expected,
        f"{name}:explicit_stop_not_used_for_switch": hs.get("stop_accepted") is False,
        f"{name}:controller_still_accepting": hs.get("invalid_submits") == 0,
        f"{name}:ledger_rows==output_frames": len(led) == hs.get("output_frames"),
        f"{name}:ledger_total==output_samples": ledger_total == hs.get("output_samples"),
        f"{name}:ledger_cursor_monotonic": regress == 0,
        f"{name}:ledger_dense_write_cursor": gap_total == 0,
        f"{name}:ledger_gens_only_old_new": len(rows_old) + len(rows_new) == len(led),
        f"{name}:ledger_no_overflow": hs.get("ledger_overflow") == 0,
        f"{name}:ring_dropped==0": hs.get("ring_dropped") == 0,
        f"{name}:frontier_violations==0": hs.get("frontier_violations") == 0,
        f"{name}:b_keeps_playing_after_switch": b_out_samples >= b_audio_bytes / 2 * 3 * 0.98,
        f"{name}:b_segment_done": b_done == 1 and len(b_segs) == 1,
        f"{name}:clean_eof_exit": str(phase.get("harness_exit", "")).startswith("exited:0")
        and hs.get("exit") == "eof",
        f"{name}:no_orphan_or_tmp_leak": (
            phase.get("leaked", {}).get("pid_a_gone") is True
            and phase.get("leaked", {}).get("pid_b_gone") is True
            and phase.get("leaked", {}).get("socket_dir_a_gone") is True
            and phase.get("leaked", {}).get("socket_dir_b_gone") is True
            and phase.get("leaked", {}).get("stray_service_pids") == 0
        ),
    })

    inj = phase.get("injection")
    if inj == "none":
        checks[f"{name}:a_completes_unaffected"] = a_done == len(a_segs) == 12
        checks[f"{name}:a_zero_error_events"] = len(phase.get("error_events_a", [])) == 0
        iso = phase.get("isolation", {})
        checks[f"{name}:two_distinct_service_pids"] = bool(iso.get("distinct_pids"))
        checks[f"{name}:both_pids_alive_at_switch"] = bool(iso.get("both_alive_at_switch"))
        checks[f"{name}:one_process_per_session_spawned_two"] = (
            iso.get("spawned_service_processes") == 2
            and iso.get("service_pids_seen_by_pgrep") == 2
        )
        checks[f"{name}:distinct_scratch_dirs"] = (
            bool(iso.get("distinct_socket_dirs")) and bool(iso.get("socket_dirs_exist"))
        )
        checks[f"{name}:scratch_dirs_recorded"] = bool(iso.get("socket_dir_a")) and bool(iso.get("socket_dir_b"))
        checks[f"{name}:ring_memfd_disjoint"] = bool(iso.get("ring_memfd_disjoint"))
        checks[f"{name}:rss_observed"] = (iso.get("vm_rss_kb_a") or 0) > 0 and (iso.get("vm_rss_kb_b") or 0) > 0
        checks[f"{name}:b_zero_error_events"] = len(phase.get("error_events_b", [])) == 0
    elif inj == "cancel":
        # V3 terminal semantics (measured, no new service behaviour): normal
        # cancel -> zero error events and zero events after cancel resolves.
        checks[f"{name}:cancel_zero_error_events"] = len(phase.get("error_events_a", [])) == 0
        checks[f"{name}:cancel_zero_events_after_terminal"] = phase.get("events_a_after_terminal") == 0
        checks[f"{name}:b_unaffected_by_a_cancel"] = (
            len(phase.get("error_events_b", [])) == 0 and b_done == 1
        )
    elif inj == "kill9":
        # docs/20 §事件映射: dead child -> exactly one terminal UNAVAILABLE
        # error on A's stream, nothing after it; B (separate process) unaffected.
        errs = phase.get("error_events_a", [])
        checks[f"{name}:kill_single_terminal_error"] = (
            len(errs) == 1 and errs[0].get("code") == "UNAVAILABLE" and errs[0].get("retryable") is False
        )
        checks[f"{name}:kill_zero_events_after_terminal"] = phase.get("events_a_after_terminal") == 0
        checks[f"{name}:b_unaffected_by_a_kill"] = (
            len(phase.get("error_events_b", [])) == 0 and b_done == 1
        )

    detail.update({
        "overlap_samples": ov,
        "stale_written_samples_after_switch": stale_written,
        "write_window_ns": {
            "gen1": window(rows_old),
            "gen2": window(rows_new),
            "gap_gen1_last_to_gen2_first": (
                window(rows_new)[0] - window(rows_old)[1]
                if window(rows_old) and window(rows_new)
                else None
            ),
        },
        "ledger_rows": len(led),
        "ledger_gap_samples": gap_total,
        "gen1_rows": len(rows_old),
        "gen2_rows": len(rows_new),
        "stale_gen1_rows_after_switch": stale_after_switch,
        "harness_discarded_stale_frames": hs.get("discarded_stale_frames"),
        "discarded_expected_from_ledger": discarded_expected,
        "harness_stale_chunks": hs.get("stale_chunks"),
        "submitted_frames": hs.get("submitted_frames"),
        "output_frames": hs.get("output_frames"),
        "output_samples": hs.get("output_samples"),
        "gen2_output_samples": b_out_samples,
        "overlap_detail": {"old_rows": len(rows_old), "new_rows": len(rows_new)},
        "b_supplied_samples_48k_equiv": b_audio_bytes // 2 * 3,
        "a_supplied_audio_bytes": sum(s.get("audio_bytes", 0) for s in a_segs),
        "a_segments_done": a_done,
        "underrun_frames": hs.get("underrun_frames"),
        "switch": phase.get("switch", {}),
        "leaked": phase.get("leaked", {}),
        "isolation_summary": {
            k: phase.get("isolation", {}).get(k)
            for k in ("pid_a", "pid_b", "socket_dir_a", "socket_dir_b",
                      "vm_rss_kb_a", "vm_rss_kb_b", "memfd_inodes_a", "memfd_inodes_b")
        },
    })
    failed = [k for k, v in checks.items() if not v]
    return {
        "phase": name,
        "injection": inj,
        "checks": checks,
        "failed_checks": failed,
        "metrics": detail,
    }


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--test", required=True, choices=["007"])
    ap.add_argument("--driver-json", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--driver-rc", default="0")
    args = ap.parse_args()

    dj = Path(args.driver_json)
    d = load_json(dj)
    per_phase = [check_phase(p, dj.parent) for p in d.get("phases", [])]
    global_checks = {
        "three_phase_switches_recorded": len(per_phase) == 3,
        "no_orphan_service_pids_at_end": d.get("final_orphan_service_pids") == [],
        "driver_rc==0": int(args.driver_rc or 0) == 0,
    }
    overlap_total = sum(p["metrics"]["overlap_samples"] for p in per_phase if "metrics" in p)
    global_checks["overlap_samples_all_phases==0"] = overlap_total == 0
    verdict = "PASS" if all(global_checks.values()) and all(not p["failed_checks"] for p in per_phase) else "FAIL"

    out = {
        "test_id": "TEST-TTS-007",
        "env_level": "E4",
        "metric": "dual independent-OS-process LtVox sessions switching at a segment "
                  "boundary on one pw_stream; overlap = wall-clock intersection of the "
                  "old/new write-out windows from the per-frame device-write-clock ledger "
                  "(issue-55 §007 重叠样本度量, P0-1 fix round)",
        "criteria": "重叠样本=0;切换后旧 generation 帧零输出(discarded 计数核对);两 session 各自独占 OS "
                    "进程(独立 scratch/ring memfd/RSS);cancel 与 kill -9 注入下无孤儿进程、临时目录零残留、"
                    "客户端事件流终态唯一(引用 V3 语义);切换不使用 explicit_stop",
        "overlap_samples_total": overlap_total,
        "global_checks": global_checks,
        "phases": per_phase,
        "verdict": verdict,
        "failed_checks": [f for p in per_phase for f in p["failed_checks"]]
        + [k for k, v in global_checks.items() if not v],
        "listening_review": "段边界听测复核（无双重发声）留人工位：本机用户音量约 5%（只读观测），"
                            "主观项不以机器判定冒充；账本 overlap=0 为机器判定口径。",
        "run_started_at": d.get("run_started_at"),
        "computed_at": datetime.now().astimezone().isoformat(timespec="seconds"),
        "notes": "E3/Fake 数字未混入；真引擎、真双进程服务、真 PipeWire 输出。判定基于 harness 逐帧 "
                 "pw_stream 写出时刻账本（wts_ns 设备写出墙钟 + 写游标样本区间）与终态统计计数器，"
                 "非人工估算，亦不再由提交侧区间构造保证。",
    }
    Path(args.out).write_text(json.dumps(out, ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(f"TEST-TTS-007: overlap_total={overlap_total} phases={len(per_phase)} "
          f"failed={len(out['failed_checks'])} -> {verdict}")
    for p in per_phase:
        if p["failed_checks"]:
            print(f"  {p['phase']}: {p['failed_checks']}")
    return 0 if verdict == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
