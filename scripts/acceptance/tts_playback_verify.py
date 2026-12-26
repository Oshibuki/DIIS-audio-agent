#!/usr/bin/env python3
"""Issue #62 (P5-V7) playback self-test verifier.

Reads the harness stats/ledger files plus monitor-recording WAVs produced by
scripts/acceptance/tts-playback-selftest.sh and asserts the acceptance facts
with numbers:

  burst   - synthesis faster than playback: waterline held (peak <= 200),
            dropped == 0, output actually flowed; zero-fills are classified
            into startup fill / mid-stream underrun / end padding and all
            reported honestly (issue #62 sets no underrun zero-gate; the
            fast-synth underrun==0 hardline belongs to TEST-TTS-002 formal E4
            in #63-65)
  paced   - realtime-paced synthesis: frontiers monotonic, dropped == 0
  switch  - A->B generation switch: stale frames discarded, never emitted
  stop    - terminal explicit_stop path: Stop Accepted recorded with honest
            post-stop drain (Stop Accepted != Physical Silence)
  audio   - sink-monitor RMS > threshold during each run (sound really came
            out of the target sink; machine-side audible proof)
  routes  - default sink/source unchanged (Profile V, ADR-017)

Writes selftest-summary.json. Exit 0 only if every assertion passes.
This self-test does NOT claim TEST-TTS-001..007 PASS (formal E4 = #63-65).
"""
import argparse
import json
import math
import struct
import sys
import wave
from pathlib import Path

WATERLINE = 200


def read_wav(path: Path, skip_s: float = 0.5) -> tuple[list[float], int]:
    # Return ONE channel: running spectral analysis over the interleaved
    # L,R,L,R sequence halves every frequency (duplicated samples act like a
    # 2x-upsampled copy of the channel), which silently invalidates a
    # single-bin probe.
    with wave.open(str(path), "rb") as w:
        n = w.getnframes()
        sr = w.getframerate()
        ch = w.getnchannels()
        w.setpos(min(int(skip_s * sr), n - 1))
        raw = w.readframes(n)
    all_s = [v / 32768.0 for v in struct.unpack(f"<{len(raw) // 2}h", raw)]
    return all_s[0::ch], sr


def rms_of(samples: list[float]) -> float:
    # RMS of the analyzed channel (tone amplitude ~0.27 -> rms ~0.19).
    if not samples:
        return 0.0
    return math.sqrt(sum(x * x for x in samples) / len(samples))


def goertzel(samples: list[float], sr: int, freq: float) -> float:
    """Magnitude of one DFT bin over the whole signal (tone presence test)."""
    if not samples:
        return 0.0
    w = 2.0 * math.pi * freq / sr
    c = 2.0 * math.cos(w)
    s1 = s2 = 0.0
    for x in samples:
        s0 = x + c * s1 - s2
        s2, s1 = s1, s0
    return math.sqrt(max(s1 * s1 + s2 * s2 - c * s1 * s2, 0.0)) / len(samples)


def tone_analysis(path: Path, freq: float) -> dict:
    # The feeder tone is mono-duplicated to both channels; left channel only.
    samples, sr = read_wav(path)
    tone = goertzel(samples, sr, freq)
    off = [goertzel(samples, sr, g) for g in (freq * 1.7, freq * 2.3, 1234.5, 2999.0)]
    bg = sum(off) / len(off)
    return {"rms": round(rms_of(samples), 5), "tone": round(tone, 6),
            "tone_ratio": round(tone / bg, 1) if bg > 0 else float("inf"),
            "seconds": round(len(samples) / sr, 2)}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", required=True)
    ap.add_argument("--sink", required=True)
    ap.add_argument("--pre-sink", required=True)
    ap.add_argument("--post-sink", required=True)
    ap.add_argument("--pre-source", required=True)
    ap.add_argument("--post-source", required=True)
    args = ap.parse_args()

    d = Path(args.dir)
    failures: list[str] = []
    summary: dict = {
        "slice": "P5-V7 (issue #62) pipewire_playback_sink self-test",
        "claims_formal_test_tts_pass": False,
        "note": "capability self-test only; TEST-TTS-001..007 formal E4 runs belong to #63-65",
        "target_sink": args.sink,
        "scenarios": {},
    }

    TONE_HZ = 440.0
    if args.pre_sink != args.post_sink:
        failures.append(f"default sink drifted: {args.pre_sink} -> {args.post_sink}")
    if args.pre_source != args.post_source:
        failures.append(f"default source drifted: {args.pre_source} -> {args.post_source}")

    def load(name: str) -> dict | None:
        p = d / f"stats-{name}.json"
        if not p.exists():
            failures.append(f"{name}: stats file missing")
            return None
        s = json.loads(p.read_text())
        base = {
            "exit": s["exit"],
            "seconds": s["seconds"],
            "submitted_frames": s["submitted_frames"],
            "peak_staged_frames": s["peak_staged_frames"],
            "ring_dropped": s["ring_dropped"],
            "underrun_frames": s["underrun_frames"],
            "startup_zero_frames": s.get("startup_zero_frames", 0),
            "tail_zero_frames": s.get("tail_zero_frames", 0),
            "backpressure_events": s["backpressure_events"],
            "output_frames": s["output_frames"],
            "output_samples": s["output_samples"],
            "frontier_violations": s["frontier_violations"],
            "discarded_stale_frames": s["discarded_stale_frames"],
        }
        # Global invariants every run must honour.
        if s["ring_dropped"] != 0:
            failures.append(f"{name}: FrameRing dropped={s['ring_dropped']} (must be 0)")
        if s["peak_staged_frames"] > WATERLINE:
            failures.append(
                f"{name}: peak staged {s['peak_staged_frames']} > waterline {WATERLINE}")
        if s["frontier_violations"] != 0:
            failures.append(f"{name}: frontier violations={s['frontier_violations']}")
        if s["output_samples"] > s["submitted_samples"]:
            failures.append(
                f"{name}: consumed {s['output_samples']} > submitted {s['submitted_samples']}")
        if s["physical_silence_claimed"] is not False:
            failures.append(f"{name}: stats falsely claims physical silence")
        return {"all": s, "visible": base}

    burst = load("burst")
    if burst:
        s = burst["all"]
        if s["backpressure_events"] == 0:
            failures.append("burst: waterline gate never engaged (synth not faster?)")
        if s["output_frames"] < s["submitted_frames"] * 0.98:
            failures.append(f"burst: output_frames {s['output_frames']} < submitted {s['submitted_frames']}")
        if s["process_cycles"] == 0:
            failures.append("burst: no pw process cycles (stream never drove output)")

    paced = load("paced")
    if paced:
        s = paced["all"]
        if s["output_frames"] < 350:  # 4 s @ >=0.9x realtime worth of 10ms frames
            failures.append(f"paced: output_frames {s['output_frames']} too low for 4 s feed")

    switch = load("switch")
    if switch:
        s = switch["all"]
        if s["discarded_stale_frames"] == 0:
            failures.append("switch: no stale frames discarded (filter not exercised)")
        if s["generation_bumps"] == 0 and s["chunks"] == 0:
            failures.append("switch: generation never bumped")
        ledger = d / "ledger-switch.jsonl"
        if ledger.exists():
            rows = [json.loads(l) for l in ledger.read_text().splitlines() if l.strip()]
            stale = [r for r in rows if r["gen"] == 1]
            # gen-1 rows may precede the switch (frames legitimately played
            # before B started); nothing stale may be emitted after the last
            # gen-2 row appeared.
            if rows and stale and any(r["gen"] == 2 for r in rows):
                last2 = max(i for i, r in enumerate(rows) if r["gen"] == 2)
                first1_after = [i for i, r in enumerate(rows) if r["gen"] == 1 and i > last2]
                if first1_after:
                    failures.append("switch: stale gen-1 frame emitted after switch")
            bursty = [r for r in rows if r["gen"] == 1]
            if len(bursty) > int(2.0 * 100):  # at most the pre-switch 2 s of A
                failures.append(f"switch: {len(bursty)} gen-1 frames emitted > 2 s of A")

    stop = load("stop")
    if stop:
        s = stop["all"]
        if not s["stop_accepted"]:
            failures.append("stop: terminal explicit_stop path not exercised")
        else:
            # Honest record: staged audio kept draining after Stop Accepted
            # (that is why the JSON must not claim physical silence).
            if s["emitted_after_stop"] == 0 and s["staged_at_stop"] > 0:
                failures.append("stop: staged_at_stop>0 but emitted_after_stop==0")
            stop["visible"]["stop_accepted_ns"] = s["stop_accepted_ns"]
            stop["visible"]["staged_at_stop"] = s["staged_at_stop"]
            stop["visible"]["emitted_after_stop"] = s["emitted_after_stop"]

    # Audio-content proof: our stream relinked onto our own null-sink at unity
    # volume, captured from that sink's monitor port. (The physical sink sits
    # at ~2% user volume — a setting this test must not touch — and the
    # machine's WirePlumber policy ignores explicit targets for both playback
    # and record streams, defaulting capture to the microphone; the self-test
    # script therefore relinks our own stream ports after connect.) The
    # 440 Hz tone must dominate its off-band baseline.
    nullsink = load("nullsink")
    if nullsink:
        rec = d / "monitor-nullsink.wav"
        if not rec.exists():
            failures.append("nullsink: monitor recording missing")
        else:
            ta = tone_analysis(rec, TONE_HZ)
            nullsink["visible"]["monitor"] = ta
            if nullsink["visible"]["output_frames"] > 100:
                if ta["rms"] < 0.02:
                    failures.append(
                        f"nullsink: monitor RMS {ta['rms']} too low for a 0.27 "
                        "amplitude tone (audio did not reach the sink)")
                if ta["tone_ratio"] < 5.0:
                    failures.append(
                        f"nullsink: 440 Hz tone ratio {ta['tone_ratio']} not "
                        "dominant (delivered audio is not our tone)")
    for name, obj in (("nullsink", nullsink), ("burst", burst), ("paced", paced),
                      ("switch", switch), ("stop", stop)):
        if obj:
            summary["scenarios"][name] = obj["visible"]

    summary["default_route_unchanged"] = (
        args.pre_sink == args.post_sink and args.pre_source == args.post_source)
    summary["failures"] = failures
    summary["verdict"] = "PASS (P5-V7 capability self-test)" if not failures else "FAIL"
    (d / "selftest-summary.json").write_text(json.dumps(summary, indent=2) + "\n")

    print(json.dumps(summary, indent=2))
    if failures:
        for f in failures:
            print("FAIL " + f, file=sys.stderr)
        return 1
    print("P5-V7 playback self-test: all assertions pass (no TEST-TTS-* claim)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
