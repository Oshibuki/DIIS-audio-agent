#!/usr/bin/env python3
"""Generate deterministic same-material PCM for the P6-V4 AEC route POC.

Outputs 48 kHz / 2ch / s16le raw PCM (no audio is committed to git):
  ref.pcm    deterministic speech-like far-end material (harmonic formant
             bursts with pauses + filtered noise); same input for both routes;
  noise.pcm  deterministic low-level ambient noise (~-52 dBFS RMS) mixed into
             the null-sink capture path as a realistic microphone noise floor;
  pilot.pcm  short near-end multi-tone burst played directly into the capture
             sink (not through the AEC reference) to sample-align raw vs cleaned
             recordings; excluded from the playback timeline by preparation.

The material is synthetic and deterministic; it is not zh-barge recorded speech
(zh-barge takes are recorded later under Q2 and never committed).
"""
import argparse
import hashlib
import json
import math
import random
import struct


def f32_bytes(samples):
    out = bytearray()
    for v in samples:
        q = int(round(v * 32767.0))
        q = max(-32767, min(32767, q))
        out += struct.pack("<hh", q, q)
    return bytes(out)


def rms_dbfs(samples):
    if not samples:
        return -120.0
    p = sum(v * v for v in samples) / len(samples)
    return 10.0 * math.log10(p + 1e-12)


def make_ref(seconds, seed):
    sr = 48000
    total = int(seconds * sr)
    rnd = random.Random(seed)
    samples = []
    lp = 0.0
    preamble_s = 0.2
    for n in range(total):
        t = n / sr
        if t < preamble_s:
            v = 0.0
        else:
            # 700 ms speech-like bursts, 300 ms pauses (aligned to 1 s grid
            # after the preamble), with slowly varying pitch / amplitude.
            phase = (t - preamble_s) % 1.0
            if phase >= 0.7:
                v = 0.0
            else:
                w = rnd.uniform(-1.0, 1.0)
                lp = 0.75 * lp + 0.25 * w
                f0 = 135.0 + 35.0 * math.sin(2.0 * math.pi * 0.31 * t)
                env = 0.55 + 0.35 * math.sin(2.0 * math.pi * 0.17 * t)
                s = 0.0
                for h in range(1, 10):
                    s += math.sin(2.0 * math.pi * f0 * h * t + 0.23 * h) / h
                v = 0.16 * env * s + 0.06 * lp
                v = max(-0.85, min(0.85, v))
        samples.append(v)
    return f32_bytes(samples), samples


def make_noise(seconds, seed):
    sr = 48000
    rnd = random.Random(seed + 1)
    samples = []
    for _ in range(int(seconds * sr)):
        v = rnd.gauss(0.0, 0.0025)  # ~-52 dBFS RMS
        v = max(-0.02, min(0.02, v))
        samples.append(v)
    return f32_bytes(samples), samples


def make_pilot(seconds):
    sr = 48000
    total = int(seconds * sr)
    samples = []
    for n in range(total):
        t = n / sr
        fade = min(1.0, n / (0.01 * sr), (total - 1 - n) / (0.01 * sr))
        v = fade * (0.16 * math.sin(2 * math.pi * 523.25 * t) +
                    0.10 * math.sin(2 * math.pi * 1000.0 * t) +
                    0.06 * math.sin(2 * math.pi * 1567.98 * t))
        samples.append(v)
    return f32_bytes(samples), samples


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out-dir", required=True)
    ap.add_argument("--ref-seconds", type=float, default=20.0)
    ap.add_argument("--noise-seconds", type=float, default=30.0)
    ap.add_argument("--pilot-seconds", type=float, default=0.2)
    ap.add_argument("--seed", type=int, default=20261226)
    args = ap.parse_args()

    import os
    os.makedirs(args.out_dir, exist_ok=True)
    ref_bytes, ref_samples = make_ref(args.ref_seconds, args.seed)
    noise_bytes, noise_samples = make_noise(args.noise_seconds, args.seed)
    pilot_bytes, pilot_samples = make_pilot(args.pilot_seconds)
    for name, data in (("ref.pcm", ref_bytes), ("noise.pcm", noise_bytes),
                       ("pilot.pcm", pilot_bytes)):
        with open(os.path.join(args.out_dir, name), "wb") as f:
            f.write(data)

    meta = {
        "schema": "diis.aec-poc.material.v1",
        "sample_rate": 48000,
        "channels": 2,
        "format": "s16le",
        "frame_ms": 10,
        "seed": args.seed,
        "ref_seconds": args.ref_seconds,
        "noise_seconds": args.noise_seconds,
        "pilot_seconds": args.pilot_seconds,
        "files": {
            "ref.pcm": {
                "bytes": len(ref_bytes),
                "frames": len(ref_samples),
                "rms_dbfs": round(rms_dbfs(ref_samples), 3),
                "sha256": sha256(os.path.join(args.out_dir, "ref.pcm")),
            },
            "noise.pcm": {
                "bytes": len(noise_bytes),
                "frames": len(noise_samples),
                "rms_dbfs": round(rms_dbfs(noise_samples), 3),
                "sha256": sha256(os.path.join(args.out_dir, "noise.pcm")),
            },
            "pilot.pcm": {
                "bytes": len(pilot_bytes),
                "frames": len(pilot_samples),
                "rms_dbfs": round(rms_dbfs(pilot_samples), 3),
                "sha256": sha256(os.path.join(args.out_dir, "pilot.pcm")),
            },
        },
        "description": (
            "deterministic synthetic speech-like far-end material + -52 dBFS "
            "ambient noise + near-end alignment pilot; not recorded zh-barge "
            "speech and not a physical acoustic path"
        ),
    }
    with open(os.path.join(args.out_dir, "material.json"), "w", encoding="utf-8") as f:
        json.dump(meta, f, ensure_ascii=False, indent=2, sort_keys=True)
        f.write("\n")
    print(json.dumps(meta, ensure_ascii=False))


if __name__ == "__main__":
    main()
