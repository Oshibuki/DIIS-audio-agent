#!/usr/bin/env python3
"""PCM chunk feeder for the diis-tts-playback-harness (issue #62 self-test).

Writes little-endian {u32 pcm_bytes, u32 generation}+payload chunks to stdout,
which is piped into the harness stdin. Input format: 16 kHz mono s16le (the
LtVox engine native rate), matching the P5 service engine output.

Scenarios:
  burst    - one 16 kHz tone segment synthesised far faster than realtime
             (exercises the 2.0 s waterline gate; no drop-oldest allowed)
  paced    - 100 ms of PCM every 100 ms (>=1x realtime natural synthesis)
  switch   - segment A (gen 1), then mid-stream generation bump to gen 2 with a
             different tone; old-generation residue must be filtered silently
  stop     - burst followed by the harness --explicit-stop-on-eof terminal path

The tone is a deterministic sine with short fades so listeners can confirm
"sound came out" by ear, and pw-record of the sink monitor can confirm it by
numbers.
"""
import argparse
import math
import struct
import sys
import time

RATE = 16000


def tone(seconds: float, freq: float, amp: float = 9000.0, phase: float = 0.0):
    n = int(seconds * RATE)
    fade = min(int(0.01 * RATE), n // 2)
    out = bytearray()
    for i in range(n):
        s = math.sin(2 * math.pi * freq * (i / RATE) + phase) * amp
        k = min(i, n - 1 - i)
        if k < fade:
            s *= k / fade
        out += struct.pack("<h", int(s))
    return bytes(out)


def emit(gen: int, pcm: bytes, chunk_bytes: int = 3200):
    off = 0
    while off < len(pcm):
        part = pcm[off:off + chunk_bytes]
        sys.stdout.buffer.write(struct.pack("<II", len(part), gen))
        sys.stdout.buffer.write(part)
        off += len(part)
    sys.stdout.buffer.flush()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--scenario", required=True,
                    choices=["burst", "paced", "switch", "stop"])
    ap.add_argument("--seconds", type=float, default=4.0)
    ap.add_argument("--chunk-seconds", type=float, default=0.1)
    ap.add_argument("--pace", choices=["realtime", "fast"], default="realtime")
    args = ap.parse_args()

    chunk_bytes = int(args.chunk_seconds * RATE) * 2
    t0 = time.monotonic()
    if args.scenario in ("burst", "stop"):
        # 6 s of audio pushed within milliseconds: playback (1x) is the clock,
        # so the waterline gate must hold staging <= 200 frames and drop
        # nothing (dropped == 0 is asserted from the harness stats).
        emit(1, tone(args.seconds, 440.0), chunk_bytes)
    elif args.scenario == "paced":
        n = int(args.seconds / args.chunk_seconds)
        for i in range(n):
            emit(1, tone(args.chunk_seconds, 660.0, phase=i * 0.7), chunk_bytes)
            if args.pace == "realtime":
                nxt = t0 + (i + 1) * args.chunk_seconds
                time.sleep(max(0.0, nxt - time.monotonic()))
    elif args.scenario == "switch":
        # Segment A: 1 s tone A @ gen 1. Then bump generation to 2 (segment
        # switch) and feed 3 s tone B; residual A frames must never reach the
        # device (discarded_stale_frames in stats).
        emit(1, tone(1.0, 440.0), chunk_bytes)
        emit(2, tone(args.seconds, 880.0), chunk_bytes)
    return 0


if __name__ == "__main__":
    sys.exit(main())
