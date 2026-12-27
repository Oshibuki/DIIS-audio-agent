#!/usr/bin/env python3
"""P6 simulation own-stream relinker (DEC-P6-013).

Target-machine fact: WirePlumber's default policy routes every Playback stream
to the default physical Sink and every Capture stream to the default physical
Source, ignoring target.object/remote_node. This process watches `pw-link -l`
and moves ONLY OUR harness streams (`diis_barge_in_harness:output_*` ->
diis-sim-playback:playback_*, `diis-sim-mic:monitor_*` ->
`diis_barge_in_harness:input_*`). It never touches other streams/nodes and
never changes the default routes. Pure planning lives in brg_e4_sim_lib.
"""
import argparse
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import brg_e4_sim_lib as simlib  # noqa: E402

STOP = False


def _stop(_signum, _frame):
    global STOP
    STOP = True


def run_pw_link(args):
    try:
        return subprocess.run(["pw-link", *args], capture_output=True, text=True, timeout=2)
    except Exception:  # noqa: BLE001
        return None


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--log", type=Path, default=None)
    ap.add_argument("--ready-file", type=Path, default=None)
    ap.add_argument("--interval-ms", type=int, default=10)
    args = ap.parse_args(argv)
    signal.signal(signal.SIGTERM, _stop)
    signal.signal(signal.SIGINT, _stop)
    log = open(args.log, "a", encoding="utf-8", buffering=1) if args.log else None

    def write_log(text):
        if log is not None:
            log.write(text + "\n")

    write_log(f"relinker start pid={os.getpid()}")
    ready_written = False
    desired_links = {
        ("diis_barge_in_harness:output_FL", "diis-sim-playback:playback_FL"),
        ("diis_barge_in_harness:output_FR", "diis-sim-playback:playback_FR"),
        ("diis-sim-mic:monitor_FL", "diis_barge_in_harness:input_FL"),
        ("diis-sim-mic:monitor_FR", "diis_barge_in_harness:input_FR"),
    }
    while not STOP:
        fully_linked = False
        try:
            listing = subprocess.run(["pw-link", "-l"], capture_output=True, text=True, timeout=2)
            if listing.returncode == 0:
                actions = simlib.plan_relinks(listing.stdout)
                _, links = simlib.parse_link_listing(listing.stdout)
                fully_linked = desired_links <= links
            else:
                actions = []
        except Exception as exc:  # noqa: BLE001
            write_log(f"pw-link failed: {exc}")
            actions = []
        # Disconnect first, then link, each phase in parallel so the capture
        # stream stops buffering the physical default source within ~1-2 frames
        # (baseline/RMS-ready must not see pre-relink ambient audio).
        for kind in ("disconnect", "link"):
            procs = []
            for action, out_port, in_port in actions:
                if action != kind:
                    continue
                cmd = (["pw-link", "-d", out_port, in_port] if kind == "disconnect"
                       else ["pw-link", out_port, in_port])
                try:
                    proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL,
                                            stderr=subprocess.DEVNULL)
                except Exception:  # noqa: BLE001
                    proc = None
                procs.append((out_port, in_port, proc))
            for out_port, in_port, proc in procs:
                rc = None
                if proc is not None:
                    try:
                        rc = proc.wait(timeout=2)
                    except Exception:  # noqa: BLE001
                        proc.kill()
                        rc = None
                write_log(f"{kind} {out_port} {in_port} rc={rc}")
        if not ready_written and args.ready_file is not None:
            argv_ready = (str(args.ready_file), f"{os.getpid()}\n")
            tmp = f"{args.ready_file}.tmp{os.getpid()}"
            with open(tmp, "w", encoding="utf-8") as handle:
                handle.write(argv_ready[1])
            os.replace(tmp, args.ready_file)
            ready_written = True
        base_ms = 2 if not fully_linked else max(2, args.interval_ms)
        if actions or not fully_linked:
            # Fast poll until both our harness output and capture inputs are
            # actually linked to the simulation nodes (a new harness opens the
            # playback stream before the capture stream, so "harness present"
            # alone is not enough); back off only when fully linked so the
            # multi-hour 009 run does not spawn pw-link ~100x/s.
            time.sleep(base_ms / 1000.0)
        else:
            time.sleep(max(base_ms, 100) / 1000.0)
    write_log("relinker stop")
    if log is not None:
        log.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
