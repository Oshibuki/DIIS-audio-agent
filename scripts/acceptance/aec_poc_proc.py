#!/usr/bin/env python3
"""Snapshot CPU ticks and RSS/PSS of PipeWire/WirePlumber processes for POC.

Route B's module-echo-cancel DSP runs inside the pipewire-pulse process (the
module is loaded there), not in the audio-worker client. This sampler measures
the system-side audio processes so route B's resource cost is attributed
honestly; route A/adapter CPU/RSS come from the probe process statistics.
"""
import argparse
import json
import os
import time


def read_proc(pid):
    base = f"/proc/{pid}"
    try:
        with open(f"{base}/comm", encoding="utf-8", errors="replace") as f:
            comm = f.read().strip()
        with open(f"{base}/cmdline", "rb") as f:
            cmdline = f.read().replace(b"\x00", b" ").decode("utf-8",
                                                          "replace").strip()
        with open(f"{base}/stat", encoding="utf-8") as f:
            stat = f.read()
        # Fields after the closing ')' of comm: state=3, ..., utime=14, stime=15,
        # starttime=22 (1-based in proc(5)).
        tail = stat.rsplit(")", 1)[1].split()
        utime = int(tail[11])
        stime = int(tail[12])
        starttime = int(tail[19])
        rss_kb = -1
        with open(f"{base}/status", encoding="utf-8") as f:
            for line in f:
                if line.startswith("VmRSS:"):
                    rss_kb = int(line.split()[1])
                    break
        pss_kb = -1
        try:
            with open(f"{base}/smaps_rollup", encoding="utf-8") as f:
                for line in f:
                    if line.startswith("Pss:"):
                        pss_kb = int(line.split()[1])
                        break
        except OSError:
            pass
        return {
            "pid": pid,
            "comm": comm,
            "cmdline": cmdline,
            "starttime": starttime,
            "utime": utime,
            "stime": stime,
            "rss_kb": rss_kb,
            "pss_kb": pss_kb,
        }
    except (OSError, ValueError, IndexError):
        return None


def snapshot():
    procs = []
    for name in sorted(os.listdir("/proc")):
        if not name.isdigit():
            continue
        pid = int(name)
        try:
            with open(f"/proc/{pid}/comm", encoding="utf-8", errors="replace") as f:
                comm = f.read().strip()
        except OSError:
            continue
        if not (comm.startswith("pipewire") or comm.startswith("wireplumber")):
            continue
        info = read_proc(pid)
        if info is not None:
            procs.append(info)
    procs.sort(key=lambda p: p["pid"])
    return {
        "schema": "diis.aec-poc.proc.v1",
        "captured_at_monotonic_ns": time.monotonic_ns(),
        "captured_at_unix": time.time(),
        "clk_tck": os.sysconf("SC_CLK_TCK"),
        "processes": procs,
    }


def cmd_snapshot(args):
    snap = snapshot()
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(snap, f, ensure_ascii=False, indent=2, sort_keys=True)
        f.write("\n")
    print(f"proc snapshot {args.out}: {len(snap['processes'])} processes")


def cmd_delta(args):
    with open(args.before, encoding="utf-8") as f:
        before = json.load(f)
    with open(args.after, encoding="utf-8") as f:
        after = json.load(f)
    t0 = before["captured_at_monotonic_ns"]
    t1 = after["captured_at_monotonic_ns"]
    wall_ms = (t1 - t0) / 1e6
    clk = before["clk_tck"]
    bmap = {(p["pid"], p["starttime"]): p for p in before["processes"]}
    amap = {(p["pid"], p["starttime"]): p for p in after["processes"]}
    rows = []
    for key in sorted(set(bmap) & set(amap)):
        b, a = bmap[key], amap[key]
        ticks = (a["utime"] - b["utime"]) + (a["stime"] - b["stime"])
        cpu_ms = ticks * 1000.0 / clk
        rows.append({
            "pid": a["pid"],
            "comm": a["comm"],
            "cmdline": a["cmdline"],
            "cpu_ms": round(cpu_ms, 3),
            "cpu_percent": round(cpu_ms / wall_ms * 100.0, 4) if wall_ms > 0 else 0.0,
            "pss_before_kb": b["pss_kb"],
            "pss_after_kb": a["pss_kb"],
            "pss_delta_kb": a["pss_kb"] - b["pss_kb"],
            "rss_before_kb": b["rss_kb"],
            "rss_after_kb": a["rss_kb"],
            "rss_delta_kb": a["rss_kb"] - b["rss_kb"],
        })
    total_cpu_ms = sum(r["cpu_ms"] for r in rows)
    out = {
        "schema": "diis.aec-poc.proc-delta.v1",
        "wall_ms": round(wall_ms, 3),
        "processes": rows,
        "total_cpu_ms": round(total_cpu_ms, 3),
        "total_cpu_percent": round(total_cpu_ms / wall_ms * 100.0, 4) if wall_ms > 0 else 0.0,
        "total_pss_delta_kb": sum(r["pss_delta_kb"] for r in rows),
        "total_rss_delta_kb": sum(r["rss_delta_kb"] for r in rows),
    }
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False, indent=2, sort_keys=True)
        f.write("\n")
    print(f"proc delta {args.out}: wall={out['wall_ms']}ms "
          f"total_cpu={out['total_cpu_percent']}%")


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("snapshot")
    s.add_argument("--out", required=True)
    s.set_defaults(fn=cmd_snapshot)
    d = sub.add_parser("delta")
    d.add_argument("--before", required=True)
    d.add_argument("--after", required=True)
    d.add_argument("--out", required=True)
    d.set_defaults(fn=cmd_delta)
    args = ap.parse_args()
    args.fn(args)


if __name__ == "__main__":
    main()
