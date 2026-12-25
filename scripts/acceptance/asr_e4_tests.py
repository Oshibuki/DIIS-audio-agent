#!/usr/bin/env python3
"""P4-V9 (#51): reproducible E4 TEST-ASR-001/002/003/004/009 runner.

Reuses asr_e4_run.sh (V7 sherpa service + diis-asr-harness) for all runs.
Reports honest metrics only; never turns E3 into E4 or hides a bad subset.

Produces raw artifacts under evidence/asr/raw/:
  EV-ASR-011-*  TEST-ASR-001 partial coverage + first-char latency (realtime long clips)
  EV-ASR-013-*  TEST-ASR-003 first partial before audio end (realtime long clips)
  EV-ASR-014-*  TEST-ASR-004 prime / no-prime first-char no-regression + accuracy observation
  EV-ASR-015-*  TEST-ASR-009 fake->sherpa switch at utterance boundary
TEST-ASR-002 (final uniqueness + CER) comes from the four-subset runs
EV-ASR-016..019 aggregated by asr_e4_report.py into EV-ASR-011-summary.json.
"""
import argparse
import array
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import asr_metrics
import asr_normalize

REPO_ROOT = Path(__file__).resolve().parents[2]
RAW = REPO_ROOT / "evidence" / "asr" / "raw"
CORPUS = REPO_ROOT / "evidence" / "asr" / "corpus"
RUNNER = REPO_ROOT / "scripts" / "acceptance" / "asr_e4_run.sh"
CV_AUDIO = Path.home() / "chotu_eval" / "clean" / "audio"
AUDIO_ROOT = Path.home() / "chotu_eval" / "diis_asr_corpus"


def rms(path: Path) -> float:
    with wave.open(str(path), "rb") as w:
        x = array.array("h")
        x.frombytes(w.readframes(w.getnframes()))
    return math.sqrt(sum(v * v for v in x) / max(1, len(x))) / 32768.0


def audio_path(subset: str, item: dict) -> Path:
    ref = item["audio_ref"]
    if ref.startswith("cv:"):
        return CV_AUDIO / ref[3:]
    if ref.startswith("/"):
        return Path(ref)
    return AUDIO_ROOT / ref


def subset_items(subset: str) -> list:
    return json.loads((CORPUS / f"{subset}.json").read_text(encoding="utf-8"))["items"]


def write_manifest(subset: str, items: list, dst: Path):
    m = json.loads((CORPUS / f"{subset}.json").read_text(encoding="utf-8"))
    m["items"] = items
    dst.write_text(json.dumps(m, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def run_e4(evidence_id: str, manifest: Path, digits: str, pace: str, harness_opts: list):
    cmd = [str(RUNNER), "--manifest", str(manifest), "--evidence-id", evidence_id,
           "--model-dir", os.environ["MODEL_DIR"], "--wav-root", str(AUDIO_ROOT),
           "--cv-audio-dir", str(CV_AUDIO), "--digits", digits, "--pace", pace, "--yes"]
    for opt in harness_opts:
        cmd += ["--harness-opt", opt]
    proc = subprocess.run(cmd, cwd=str(REPO_ROOT), capture_output=True, text=True)
    if proc.returncode != 0:
        raise RuntimeError(f"asr_e4_run.sh failed for {evidence_id}:\n{proc.stdout[-2000:]}\n{proc.stderr[-2000:]}")
    return clips_from(RAW / f"{evidence_id}.stdout.txt")


def clips_from(path: Path) -> list:
    return [json.loads(l[len("CLIP_JSON "):])
            for l in path.read_text(encoding="utf-8").splitlines()
            if l.startswith("CLIP_JSON ")]


def long_report(clips: list, items: int):
    lats = [c["first_partial_t_ms"] for c in clips if c.get("first_partial_t_ms", -1) >= 0]
    # first_partial_rel_ms is negative when the first partial arrives
    # before the audio ends (the TEST-ASR-003 pass condition), so only drop
    # missing values -- never values < 0.
    pos = [c["first_partial_rel_ms"] for c in clips
           if c.get("first_partial_rel_ms") is not None]
    report = {
        "test": "TEST-ASR-001/003", "mode": "realtime", "digits": "keep",
        "items": items, "clips": len(clips),
        "partial_covered": sum(1 for c in clips if c.get("partial_events", 0) >= 1),
        "first_partial_latency_ms": asr_metrics.summarize(lats),
        "first_partial_position_ms": asr_metrics.summarize(pos),
        "first_partial_before_audio_end": sum(1 for c in clips if c.get("first_partial_before_audio_end")),
        "terminal_unique_ok": sum(1 for c in clips
                                  if c.get("final_events", 0) + c.get("error_events", 0) == 1),
        "normalizer_sha256": asr_normalize.script_sha256(),
        "excluded_low_energy_zh_base": ["zh-base-012", "zh-base-044", "zh-base-085", "zh-base-131"],
    }
    (RAW / "EV-ASR-011-long.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print("TEST-ASR-001/003", json.dumps(report, ensure_ascii=False))
    return report


def prime_report(prime_items: list, c_primed: list, c_noprime: list):
    """TEST-ASR-004 under the DEC-P4-015 revised criterion (approved 2026-12-25).

    Pass line: prime does not degrade vs the no-prime baseline over the same
    clips (identical final text, identical partial counts, delta >= 0). The
    vs-reference agreement is reported separately as model first-char accuracy
    with no pass threshold.
    """
    refs = {it["id"]: it["ref_text"] for it in prime_items}
    f_primed = {c["id"]: c.get("final_text", "") for c in c_primed}
    f_noprime = {c["id"]: c.get("final_text", "") for c in c_noprime}
    p_primed = {c["id"]: c.get("partial_events", 0) for c in c_primed}
    p_noprime = {c["id"]: c.get("partial_events", 0) for c in c_noprime}
    no_regression = asr_metrics.first_char_no_regression(
        refs, f_primed, f_noprime, p_primed, p_noprime, "keep")
    report = {
        "test": "TEST-ASR-004", "items": len(prime_items), "preroll_ms": 300,
        "criterion": "no_regression_vs_no_prime_baseline (DEC-P4-015)",
        "pass": no_regression["pass"],
        "final_text_identical": no_regression["final_text_identical"],
        "partial_count_identical": no_regression["partial_count_identical"],
        "with_prime_first_char_retention": no_regression["model_first_char_accuracy_with_prime"],
        "no_prime_first_char_retention": no_regression["model_first_char_accuracy_no_prime"],
        "first_char_delta": no_regression["delta"],
        "with_prime_avg_partials": sum(p_primed.values()) / len(p_primed),
        "no_prime_avg_partials": sum(p_noprime.values()) / len(p_noprime),
        "normalizer_sha256": asr_normalize.script_sha256(),
    }
    (RAW / "EV-ASR-014-prime.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print("TEST-ASR-004", json.dumps(report, ensure_ascii=False))
    return report


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--phase", choices=("long", "prime", "switch", "all"), default="all")
    ap.add_argument("--recompute-long", action="store_true",
                    help="recompute EV-ASR-011-long.json from the committed "
                         "EV-ASR-011.stdout.txt without re-running the audio")
    ap.add_argument("--recompute-prime", action="store_true",
                    help="recompute EV-ASR-014-prime.json from the committed "
                         "EV-ASR-014-primed/noprime stdout without re-running the audio")
    args = ap.parse_args(argv)
    RAW.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="diis-e4-tests-"))
    try:
        if args.recompute_long:
            clips = clips_from(RAW / "EV-ASR-011.stdout.txt")
            long_report(clips, len(clips))
            return 0
        if args.recompute_prime:
            prime_items = subset_items("zh-base")[:30]
            c_primed = clips_from(RAW / "EV-ASR-014-primed.stdout.txt")
            c_noprime = clips_from(RAW / "EV-ASR-014-noprime.stdout.txt")
            prime_report(prime_items, c_primed, c_noprime)
            return 0
        if args.phase in ("long", "all"):
            # TEST-ASR-001 / 003: realtime long clips with enough acoustic energy.
            long_items = [it for it in subset_items("zh-base")
                          if it["duration_ms"] >= 5000 and rms(audio_path("zh-base", it)) >= 0.01][:10]
            mf = tmp / "zh-base-long.json"
            write_manifest("zh-base", long_items, mf)
            clips = run_e4("EV-ASR-011", mf, "keep", "realtime", ["--tail-silence-ms", "1500"])
            long_report(clips, len(long_items))
        if args.phase in ("prime", "all"):
            # TEST-ASR-004: same clips, prime (300 ms) vs no-prime baseline.
            prime_items = subset_items("zh-base")[:30]
            mf = tmp / "zh-base-prime.json"
            write_manifest("zh-base", prime_items, mf)
            c_primed = run_e4("EV-ASR-014-primed", mf, "keep", "offline", ["--preroll-ms", "300"])
            c_noprime = run_e4("EV-ASR-014-noprime", mf, "keep", "offline", ["--preroll-ms", "0"])
            prime_report(prime_items, c_primed, c_noprime)
        if args.phase in ("switch", "all"):
            # TEST-ASR-009: switch fake -> sherpa at utterance boundary (two service runs).
            all_items = subset_items("zh-num")[:10]
            first, second = all_items[:5], all_items[5:]
            mf1, mf2 = tmp / "switch-fake.json", tmp / "switch-sherpa.json"
            write_manifest("zh-num", first, mf1)
            write_manifest("zh-num", second, mf2)
            svc = REPO_ROOT / "build" / "native-sherpa" / "services" / "asr" / "diis-asr-service"
            harness = REPO_ROOT / "build" / "native-sherpa" / "services" / "asr" / "diis-asr-harness"
            events = []
            # Two sequential service processes: fake handles utterances 1..5,
            # sherpa handles 6..10; the switch occurs exactly at the boundary.
            for tag, engine, mf in (("fake", "fake", mf1), ("sherpa", "sherpa", mf2)):
                ev = RAW / f"EV-ASR-015-{tag}-events.jsonl"
                sock = tmp / f"{tag}.sock"
                log = RAW / f"EV-ASR-015-{tag}.stdout.txt"
                proc = subprocess.Popen(
                    ["env", "-u", "LD_LIBRARY_PATH", str(svc),
                     "--socket", str(sock), "--engine", engine,
                     "--model-dir", os.environ["MODEL_DIR"], "--num-threads", "2"],
                    stdout=open(log, "w"), stderr=subprocess.STDOUT)
                try:
                    for _ in range(100):
                        if sock.exists():
                            break
                        if proc.poll() is not None:
                            raise RuntimeError(f"switch service {tag} exited early; see {log}")
                        import time
                        time.sleep(0.1)
                    h = subprocess.run([str(harness), "--manifest", str(mf), "--socket", str(sock),
                                        "--events", str(ev), "--pace", "offline",
                                        "--wav-root", str(AUDIO_ROOT)], capture_output=True, text=True)
                    if h.returncode != 0:
                        raise RuntimeError(f"switch harness {tag} failed: {h.stderr[-1000:]}")
                finally:
                    proc.terminate()
                    proc.wait()
                events += [json.loads(l) for l in ev.read_text(encoding="utf-8").splitlines() if l.strip()]
            finals = asr_metrics.final_uniqueness(events)
            expected = {it["id"] for it in all_items}
            got = set(finals.keys())
            report = {
                "test": "TEST-ASR-009", "engine_order": ["fake", "sherpa"],
                "utterances": len(all_items), "terminal_unique": finals,
                "lost": sorted(expected - got), "duplicated": sorted(
                    uid for uid, c in finals.items() if c["final"] + c["error"] != 1),
                "crosstalk": asr_metrics.crosstalk(events, expected),
            }
            (RAW / "EV-ASR-015-switch.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
            print("TEST-ASR-009", json.dumps(report, ensure_ascii=False))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
