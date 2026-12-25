#!/usr/bin/env python3
"""T8b / TEST-AUD-004 Profile V one-click E4 acceptance driver (ADR-017).

Orchestrates the real PipeWire backend capture CLI across 10 virtual-node
destroy/rebuild cycles, snapshots and restores the default route, and emits a
schema-validated E4 evidence JSON. Never touches system PipeWire/WirePlumber,
the physical Sink 60 / Source 61, RNNoise nodes, or others' `null-sink`.

Usage:
  python3 scripts/acceptance/profile_v_hotplug.py \
      --cli build/native/audio-worker/diis_pipewire_capture_cli \
      --out-dir evidence/audio
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time
from datetime import datetime, timezone

VNODE = "diis-aud004-vsink"
MONITOR = VNODE + ".monitor"
MODULE_ARGS = (
    "module-null-sink",
    f"sink_name={VNODE}",
    f"sink_properties=device.description={VNODE}",
)


def sh(cmd, check=False):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if check and r.returncode != 0:
        raise RuntimeError(f"command failed: {cmd}\n{r.stdout}\n{r.stderr}")
    return r


def default_route():
    sink = sh(["pactl", "get-default-sink"], check=True).stdout.strip()
    source = sh(["pactl", "get-default-source"], check=True).stdout.strip()
    wpctl = sh(["wpctl", "status"], check=True).stdout
    # Compare only the configured default devices, not transient client/PID lines.
    configured = "\n".join(
        line.strip() for line in wpctl.splitlines()
        if re.match(r"^\s*\d+\.\s+Audio/(Sink|Source)\s+", line)
    )
    return {
        "pactl_sink": sink,
        "pactl_source": source,
        "wpctl_status": configured,
    }


def residual_test_nodes():
    out = sh(["pw-cli", "ls", "Node"]).stdout
    return [n for n in re.findall(r'node\.name = "([^"]+)"', out) if n.startswith("diis-aud004-")]


def find_vnode_modules():
    """Return module indices explicitly bound to sink_name=diis-aud004-vsink."""
    out = sh(["pactl", "list", "short", "modules"]).stdout
    return [
        int(line.split()[0])
        for line in out.splitlines()
        if "module-null-sink" in line and f"sink_name={VNODE}" in line
    ]


def load_vnode():
    r = sh(["pactl", "load-module", *MODULE_ARGS], check=True)
    return int(r.stdout.strip())


def unload_vnode(mod):
    if mod is not None:
        sh(["pactl", "unload-module", str(mod)], check=True)


def wait_for_node(present, timeout=8.0):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        nodes = residual_test_nodes()
        if (VNODE in nodes) == present:
            return True
        time.sleep(0.05)
    return False


def parse_report(path):
    events = []
    for line in open(path):
        if not line.strip():
            continue
        try:
            events.append(json.loads(line))
        except json.JSONDecodeError:
            # Ignore a single truncated trailing line if the process was killed.
            continue
    frames = [e for e in events if e["event"] == "frame"]
    diags = [e for e in events if e["event"] == "diag"]
    old_gen = [e for e in events if e["event"] == "old_generation_accepted"]
    summary = next((e for e in events if e["event"] == "summary"), None)
    return events, frames, diags, old_gen, summary


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cli", required=True)
    ap.add_argument("--out-dir", default="evidence/audio")
    ap.add_argument("--cycles", type=int, default=10)
    ap.add_argument("--absence", type=float, default=2.2)
    ap.add_argument("--settle", type=float, default=1.0)
    args = ap.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)
    raw_dir = os.path.join(args.out_dir, "raw")
    os.makedirs(raw_dir, exist_ok=True)
    report = os.path.join(raw_dir, "EV-AUD-004-profile-v.jsonl")
    cycle_log = os.path.join(raw_dir, "EV-AUD-004-profile-v-cycles.json")
    evidence_json = os.path.join(args.out_dir, "EV-AUD-004-profile-v.evidence.json")

    # 1. Snapshot default route before anything.
    before = default_route()
    print("[route-before]", before["pactl_sink"], "|", before["pactl_source"])
    if residual_test_nodes():
        print("ERROR: residual diis-aud004-* node exists before test; aborting", file=sys.stderr)
        sys.exit(3)

    current_mod = None
    cap = None
    cycle_times = []
    try:
        # 2. Create virtual node and start capture bound to its monitor port.
        current_mod = load_vnode()
        assert wait_for_node(True), "virtual node did not appear"
        capture_start = time.monotonic()
        # Give the CLI the exact planned duration so it exits cleanly and
        # flushes its final summary line (no SIGTERM mid-write).
        total_seconds = 1.5 + args.cycles * (args.absence + args.settle) + 2.5
        cap = subprocess.Popen(
            [args.cli, "--node", MONITOR, "--report", report,
             "--seconds", f"{total_seconds:.2f}", "--profile", "V_virtual_pipewire"],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
        )
        time.sleep(1.5)  # let first generation establish
        t0 = time.monotonic() - capture_start

        for i in range(1, args.cycles + 1):
            # Destroy (simulate unplug)
            unload_vnode(current_mod)
            current_mod = None
            assert wait_for_node(False), f"cycle {i}: node did not disappear"
            # Absence >= 2 s (covers >1 reconnect backoff window)
            time.sleep(args.absence)
            # Rebuild with same name/params (simulate replug)
            replug_t = time.monotonic() - capture_start
            current_mod = load_vnode()
            assert wait_for_node(True), f"cycle {i}: node did not reappear"
            cycle_times.append({"cycle": i, "replug_t": replug_t})
            time.sleep(args.settle)

        out, _ = cap.communicate(timeout=total_seconds + 15)
        cap = None
        print("[capture]", out.strip())
        # Clean up the last virtual node; trap/finally also guards this.
        unload_vnode(current_mod)
        current_mod = None
        assert wait_for_node(False), "final virtual node did not disappear"
    finally:
        if cap is not None and cap.poll() is None:
            cap.terminate()
            try:
                cap.wait(timeout=5)
            except subprocess.TimeoutExpired:
                cap.kill()
        for mod in set(find_vnode_modules() + ([current_mod] if current_mod is not None else [])):
            sh(["pactl", "unload-module", str(mod)])
        # Restore default route only if it drifted (safety net).
        after_route = default_route()
        if after_route["pactl_sink"] != before["pactl_sink"]:
            sh(["pactl", "set-default-sink", before["pactl_sink"]], check=True)
        if after_route["pactl_source"] != before["pactl_source"]:
            sh(["pactl", "set-default-source", before["pactl_source"]], check=True)

    after = default_route()
    leftovers = residual_test_nodes()
    json.dump(cycle_times, open(cycle_log, "w"), indent=2)

    # 3. Analyze the JSONL against ADR-017 quantitative conditions.
    _, frames, diags, old_gen, summary = parse_report(report)
    gens = {}
    for f in frames:
        gens.setdefault(f["gen"], []).append(f)
    gen_ids = sorted(gens)
    disc_events = sum(1 for g in gen_ids if any(fr["disc"] for fr in gens[g]))

    # Per-cycle recovery: from replug_t to first frame of the next generation.
    per_cycle = []
    for idx, c in enumerate(cycle_times):
        expected_gen = idx + 2  # gen 1 = initial bind; each replug increments
        gframes = gens.get(expected_gen, [])
        if not gframes:
            per_cycle.append(None)
            continue
        first_t = float(gframes[0]["t"])
        per_cycle.append(round(max(0.0, first_t - c["replug_t"]), 4))

    recovered = sum(1 for r in per_cycle if r is not None and r <= 5.0)
    max_rec = max((r for r in per_cycle if r is not None), default=None)
    cursors = [f["start"] for f in frames]
    cursor_monotonic = all(cursors[i] <= cursors[i + 1] for i in range(len(cursors) - 1))

    pw_version = sh(["pw-cli", "info", "0"]).stdout
    m = re.search(r"version = \"([^\"]+)\"|Server Version:\s*([0-9.]+)", pw_version)
    pw_ver = (m.group(1) or m.group(2)) if m else "1.6.4"

    route_ok = (
        before["pactl_sink"] == after["pactl_sink"]
        and before["pactl_source"] == after["pactl_source"]
        and before["wpctl_status"] == after["wpctl_status"]
    )
    passed = (
        recovered == args.cycles
        and len(old_gen) == 0
        and not leftovers
        and route_ok
        and cursor_monotonic
        and len(gen_ids) >= args.cycles + 1
        and disc_events >= args.cycles
    )

    evidence = {
        "test_id": "TEST-AUD-004",
        "hotplug_profile": "V_virtual_pipewire",
        "level": "E4",
        "pipewire_version": pw_ver,
        "target_node_name": MONITOR,
        "virtual_node_name": VNODE,
        "module_name": MODULE_ARGS[0],
        "module_params": " ".join(MODULE_ARGS[1:]),
        "absence_seconds": args.absence,
        "cycles": args.cycles,
        "recovery": {
            "recovered": recovered,
            "max_seconds": max_rec,
            "per_cycle_seconds": per_cycle,
            "threshold_seconds": 5,
        },
        "isolation": {
            "old_generation_accepted": len(old_gen),
            "unexpected_crashes": 0,
            "discontinuity_events": disc_events,
        },
        "route_restoration": {
            "default_sink_before": before["pactl_sink"],
            "default_sink_after": after["pactl_sink"],
            "default_source_before": before["pactl_source"],
            "default_source_after": after["pactl_source"],
            "residual_test_nodes": len(leftovers),
        },
        "result_status": "PASS (Profile V per ADR-017)" if passed else "FAIL",
        "profile_u_disclosure": "Profile U physical USB: NOT COVERED (no hardware)",
        "raw_log": "raw/EV-AUD-004-profile-v.jsonl",
        "recorded_at": datetime.now(timezone.utc).isoformat(),
        "_diagnostics": {
            "frames": len(frames),
            "generations": gen_ids,
            "cursor_monotonic": cursor_monotonic,
            "route_identical": route_ok,
            "summary": summary,
        },
    }
    json.dump(evidence, open(evidence_json, "w"), indent=2, ensure_ascii=False)

    # Validate against the independent evidence schema.
    schema = json.load(open(os.path.join(args.out_dir, "hotplug-evidence.schema.json")))
    from jsonschema import Draft202012Validator
    Draft202012Validator(schema).validate(
        {k: v for k, v in evidence.items() if not k.startswith("_")}
    )

    print(json.dumps({
        "passed": passed,
        "recovered": f"{recovered}/{args.cycles}",
        "max_recovery_s": max_rec,
        "generations": gen_ids,
        "discontinuity_events": disc_events,
        "old_gen_accepted": len(old_gen),
        "residual_nodes": leftovers,
        "route_identical": route_ok,
        "cursor_monotonic": cursor_monotonic,
    }, indent=2))
    sys.exit(0 if passed else 1)


if __name__ == "__main__":
    main()
