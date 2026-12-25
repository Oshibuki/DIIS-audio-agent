#!/usr/bin/env python3
"""Analyze E4 raw JSONL logs for TEST-AUD-001/002/004/005 (honest metrics).

Raw PCM never enters git; only descriptors and metrics are logged. Xruns and
gaps are recorded as-is, never beautified.
"""
import argparse
import json
import os
import sys


def load(path):
    events = []
    for line in open(path):
        if not line.strip():
            continue
        try:
            events.append(json.loads(line))
        except json.JSONDecodeError:
            continue
    return events


def analyze_capture(path):
    """TEST-AUD-001 (30 min continuous) + TEST-AUD-002 (sample cursor monotonic)."""
    events = load(path)
    frames = [e for e in events if e["event"] == "frame"]
    summary = next((e for e in events if e["event"] == "summary"), None)
    old_gen = [e for e in events if e["event"] == "old_generation_accepted"]
    assert frames, "no frames in capture"

    # Every gap (start != prev_end) must be marked discontinuity.
    unmarked_gaps = []
    cursor_violations = []
    prev_end = None
    prev_start = None
    for f in frames:
        start, end = f["start"], f["end"]
        if prev_end is not None and start < prev_end:
            cursor_violations.append((f["seq"], prev_end, start))
        if prev_start is not None and start < prev_start:
            cursor_violations.append((f["seq"], prev_start, start))
        if prev_end is not None and start != prev_end and not f["disc"]:
            unmarked_gaps.append((f["seq"], prev_end, start))
        prev_start, prev_end = start, end

    xrun = summary["xrun"] if summary else 0
    dropped = summary["dropped"] if summary else 0
    disc = sum(1 for f in frames if f["disc"])
    return {
        "seconds": float(summary["seconds"]) if summary else None,
        "frames": len(frames),
        "xrun": xrun,
        "dropped": dropped,
        "discontinuity_frames": disc,
        "unmarked_gaps": len(unmarked_gaps),
        "cursor_violations": len(cursor_violations),
        "old_generation_accepted": len(old_gen),
        "first_t": frames[0]["t"],
        "last_t": frames[-1]["t"],
        "sample_rate": 48000,
        "frame_samples": 480,
        "expect_30min": (float(summary["seconds"]) >= 1800) if summary else False,
    }


def analyze_hotplug(path):
    """TEST-AUD-005 E4: generation increments on device switch, old frames rejected."""
    events = load(path)
    frames = [e for e in events if e["event"] == "frame"]
    old_gen = [e for e in events if e["event"] == "old_generation_accepted"]
    gens = sorted({f["gen"] for f in frames})
    gen_first = {}
    for f in frames:
        gen_first.setdefault(f["gen"], float(f["t"]))
    return {
        "generations": gens,
        "generation_count": len(gens),
        "strictly_increasing": gens == list(range(1, len(gens) + 1)),
        "old_generation_accepted": len(old_gen),
        "gen_first_t": {str(k): v for k, v in gen_first.items()},
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--mode", choices=["capture", "hotplug"], required=True)
    ap.add_argument("--input", required=True)
    ap.add_argument("--output", required=True)
    args = ap.parse_args()
    result = analyze_capture(args.input) if args.mode == "capture" else analyze_hotplug(args.input)
    with open(args.output, "w") as f:
        json.dump(result, f, indent=2, ensure_ascii=False)
    print(json.dumps(result, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
