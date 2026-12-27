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
    while not STOP:
        try:
            listing = subprocess.run(["pw-link", "-l"], capture_output=True, text=True, timeout=2)
            actions = simlib.plan_relinks(listing.stdout) if listing.returncode == 0 else []
        except Exception as exc:  # noqa: BLE001
            write_log(f"pw-link failed: {exc}")
            actions = []
        for action, out_port, in_port in actions:
            if action == "disconnect":
                result = run_pw_link(["-d", out_port, in_port])
            else:
                result = run_pw_link([out_port, in_port])
            rc = None if result is None else result.returncode
            write_log(f"{action} {out_port} {in_port} rc={rc}")
        if not ready_written and args.ready_file is not None:
            argv_ready = (str(args.ready_file), f"{os.getpid()}\n")
            tmp = f"{args.ready_file}.tmp{os.getpid()}"
            with open(tmp, "w", encoding="utf-8") as handle:
                handle.write(argv_ready[1])
            os.replace(tmp, args.ready_file)
            ready_written = True
        if actions:
            time.sleep(max(2, args.interval_ms) / 1000.0)
        else:
            time.sleep(max(2, args.interval_ms) / 1000.0)
    write_log("relinker stop")
    if log is not None:
        log.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
