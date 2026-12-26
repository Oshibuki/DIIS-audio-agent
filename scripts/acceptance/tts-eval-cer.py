#!/usr/bin/env python3
"""P5-V11 (#66) reference CER pipeline (docs/21 §参考 CER).

For every offline batch (LtVox voices + MeloTTS):
  1. unify audio to 16 kHz mono s16le WAV under <EVAL_ROOT>/asr16k/<candidate>/
     (LtVox outputs are native 16k: verified and copied; MeloTTS 44.1k is
     resampled with ffmpeg pcm_s16le; the loudness-normalised blind-pack WAVs
     are NEVER fed here - CER uses pre-normalization 16 kHz resampled audio);
  2. transcribe via the accepted P4 chain: `diis-asr-service --engine sherpa`
     (bilingual-zh-en-int8) + `diis-asr-harness --pace offline`
     (rtf_mode=offline feeding, docs/21);
  3. score with the frozen P4 normaliser and metric code (asr_normalize.py +
     asr_metrics.cer, digits="keep") - hashes recorded.

CER here is a RELATIVE REFERENCE ONLY (docs/21 §原则 3): the judge ASR has its
own error floor, so numbers never serve as quality PASS/FAIL and are not
acceptance criteria.

Usage: npm run eval:tts:cer -- [--candidates ltvox-01,ltvox-02,ltvox-03,melotts]
                               [--limit N]
                               [--style 0,2,3]   # LtVox style-scan lanes (#67)
"""
import argparse
import hashlib
import json
import os
import shutil
import signal
import statistics
import subprocess
import sys
import time
import wave
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "scripts" / "acceptance"))

import asr_metrics  # noqa: E402  (frozen P4 metric contract, digits="keep")

CORPUS = REPO_ROOT / "evidence/tts/corpus/tts-eval-corpus.json"
RAW_DIR = REPO_ROOT / "evidence/tts/raw"
BATCHES = {
    "ltvox-01": RAW_DIR / "ltvox-01-batch.json",
    "ltvox-02": RAW_DIR / "ltvox-02-batch.json",
    "ltvox-03": RAW_DIR / "ltvox-03-batch.json",
    "melotts": RAW_DIR / "melotts-batch.json",
}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def eval_root(cli: str | None) -> Path:
    raw = cli or os.environ.get(
        "DIIS_TTS_EVAL_ROOT",
        str(Path(os.environ.get("XDG_DATA_HOME", str(Path.home() / ".local/share")))
            / "diis" / "eval" / "tts-p5-v11"))
    return Path(raw).expanduser().resolve()


def asr_model_dir() -> Path:
    env = os.environ.get("DIIS_SHERPA_MODEL_DIR", "")
    if env:
        return Path(env).expanduser()
    hits = sorted(Path.home().glob(
        "WorkBuddy/spaces/*/ltvox-personal-voice/tools/asr/models/bilingual-zh-en-int8"))
    if not hits:
        raise SystemExit("ASR model dir not found; set DIIS_SHERPA_MODEL_DIR")
    return hits[0]


def verify_16k_mono(path: Path) -> bool:
    with wave.open(str(path), "rb") as w:
        return (w.getframerate() == 16000 and w.getnchannels() == 1
                and w.getsampwidth() == 2)


def unify(candidate: str, src: Path, dst_dir: Path) -> dict:
    dst = dst_dir / f"{src.name}"
    dst.parent.mkdir(parents=True, exist_ok=True)
    if candidate.startswith("ltvox"):
        if not verify_16k_mono(src):
            raise SystemExit(f"{src} is not 16k mono s16le")
        shutil.copyfile(src, dst)
        how = "copy (native 16 kHz mono s16le)"
    else:
        subprocess.run(
            ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", str(src),
             "-ac", "1", "-ar", "16000", "-c:a", "pcm_s16le", str(dst)],
            check=True, timeout=120)
        how = "ffmpeg -ac 1 -ar 16000 -c:a pcm_s16le"
    with wave.open(str(dst), "rb") as w:
        return {"id": src.stem, "bytes": dst.stat().st_size,
                "duration_ms": round(w.getnframes() * 1000 / w.getframerate())}, how


def run_harness(service: Path, harness: Path, sock_dir: Path, model_dir: Path,
                wav_root: Path, manifest: Path, events: Path, stdout_log: Path,
                num_threads: int) -> list:
    # diis-asr-service refuses sockets whose parent dir is not 0700 (docs/20 §目录与权限)
    run_dir = sock_dir / f"run-{os.getpid()}"
    run_dir.mkdir(parents=True, exist_ok=True)
    os.chmod(run_dir, 0o700)
    sock = run_dir / "asr.sock"
    svc_log = sock_dir / (stdout_log.name.replace("harness", "service") + ".log")
    env = dict(os.environ)
    env.pop("LD_LIBRARY_PATH", None)
    hp = None
    with svc_log.open("w", encoding="utf-8") as svc_out:
        proc = subprocess.Popen(
            [str(service), "--socket", str(sock), "--engine", "sherpa",
             "--model-dir", str(model_dir), "--num-threads", str(num_threads)],
            stdout=svc_out, stderr=subprocess.STDOUT, env=env)
        try:
            for _ in range(300):
                if sock.exists():
                    break
                if proc.poll() is not None:
                    svc_out.flush()
                    raise SystemExit(f"diis-asr-service exited early; see {svc_log}: "
                                     f"{svc_log.read_text()[:400]}")
                time.sleep(0.1)
            else:
                raise SystemExit("service socket never appeared")
            hp = subprocess.run(
                [str(harness), "--socket", str(sock), "--manifest", str(manifest),
                 "--wav-root", str(wav_root), "--events", str(events),
                 "--pace", "offline"],
                capture_output=True, text=True, timeout=7200, env=env)
            stdout_log.write_text(hp.stdout + "\n" + hp.stderr, encoding="utf-8")
            if hp.returncode != 0:
                raise SystemExit(f"harness rc={hp.returncode}; see {stdout_log}")
        finally:
            if proc.poll() is None:
                proc.send_signal(signal.SIGTERM)
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=5)
            shutil.rmtree(run_dir, ignore_errors=True)
    clips = []
    for line in hp.stdout.splitlines():
        if line.startswith("CLIP_JSON "):
            clips.append(json.loads(line[len("CLIP_JSON "):]))
    return clips


def main(argv) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--candidates", default="ltvox-01,ltvox-02,ltvox-03,melotts")
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--style", default="",
                    help="comma list of LtVox style ids (e.g. 0,2,3): score the "
                         "<voice>-style<N> scan lanes instead of main batches")
    ap.add_argument("--num-threads", type=int, default=2)
    ap.add_argument("--eval-root", default=None)
    ap.add_argument("--build-dir", default=str(REPO_ROOT / "build/native-sherpa"))
    args = ap.parse_args(argv)

    build = Path(args.build_dir)
    service = build / "services/asr/diis-asr-service"
    harness = build / "services/asr/diis-asr-harness"
    for b in (service, harness):
        if not b.is_file():
            raise SystemExit(f"missing {b}; run test:native:model-services (SHERPA ON) first")

    corpus = json.loads(CORPUS.read_text(encoding="utf-8"))
    refs = {it["id"]: it["text"] for it in corpus["items"]}
    subsets = {it["id"]: it["subset"] for it in corpus["items"]}
    root = eval_root(args.eval_root)
    work = root / "cer"
    work.mkdir(parents=True, exist_ok=True)
    model_dir = asr_model_dir()

    normalizer_sha = sha256_file(REPO_ROOT / "scripts/acceptance/asr_normalize.py")
    metrics_sha = sha256_file(REPO_ROOT / "scripts/acceptance/asr_metrics.py")
    ffmpeg = shutil.which("ffmpeg")
    ffmpeg_info = ({"sha256": sha256_file(Path(ffmpeg)),
                    "version": subprocess.run([ffmpeg, "-version"], capture_output=True,
                                              text=True).stdout.splitlines()[0]}
                   if ffmpeg else None)
    common = {
        "corpus_sha256": corpus["corpus_sha256"],
        "generated_on": time.strftime("%Y-%m-%d"),
        "asr": {
            "model": "bilingual-zh-en-int8",
            "model_dir_masked": "<ASR_MODEL_DIR>",
            "chain": "diis-asr-service --engine sherpa + diis-asr-harness --pace offline",
            "rtf_mode": "offline",
            "num_threads": args.num_threads,
            "build": "build/native-sherpa (P4 accepted binaries)",
        },
        "scoring": {
            "normalizer": "scripts/acceptance/asr_normalize.py",
            "normalizer_sha256": normalizer_sha,
            "metrics": "scripts/acceptance/asr_metrics.py (cer, (S+D+I)/N)",
            "metrics_sha256": metrics_sha,
            "digits": "keep",
        },
        "audio_unify": {
            "target": "16 kHz mono s16le",
            "ltvox": "copy (native)",
            "melotts": "ffmpeg -ac 1 -ar 16000 -c:a pcm_s16le",
            "ffmpeg": ffmpeg_info,
            "output_dir_masked": "<EVAL_ROOT>/asr16k/<candidate>/",
            "note": "CER runs on pre-loudness-normalization audio only (docs/21).",
        },
        "disclaimer": "参考 CER 仅作同清单（同一 corpus_sha256）候选间相对比较与整句崩坏筛查；"
                      "裁判 ASR 存在自身误差底噪，数字不作为音质 PASS/FAIL 判据、不写入验收标准（docs/21 §原则3）。",
    }
    # --style N[,M…]: score the <voice>-style<N> scan lanes (manifest in RAW_DIR,
    # WAVs under <EVAL_ROOT>/ltvox/wav/<voice>/style<N>/) instead of main batches;
    # MeloTTS has no style lanes and is skipped in that mode.
    styles = [s.strip() for s in args.style.split(",") if s.strip()]
    if styles and any(not s.isdigit() for s in styles):
        raise SystemExit("--style values must be integers (e.g. 0,2,3)")
    lanes = []
    for cand in [c for c in args.candidates.split(",") if c]:
        if styles:
            if not cand.startswith("ltvox"):
                continue
            for st in styles:
                lanes.append((f"{cand}-style{st}", RAW_DIR / f"{cand}-style{st}-batch.json",
                              root / "ltvox" / "wav" / cand / f"style{st}"))
        else:
            src = (root / "ltvox" / "wav" / cand) if cand.startswith("ltvox") \
                else (root / "melotts" / "wav")
            lanes.append((cand, BATCHES[cand], src))
    summaries = {}
    for lane, batch_path, src_dir in lanes:
        if not batch_path.is_file():
            raise SystemExit(f"batch manifest missing: {batch_path}")
        batch = json.loads(batch_path.read_text(encoding="utf-8"))
        if batch["corpus_sha256"] != corpus["corpus_sha256"]:
            raise SystemExit(f"{lane} batch references a different corpus sha256")
        dst_dir = root / "asr16k" / lane
        items = [it for it in batch["items"] if it["status"] == "ok"]
        if args.limit:
            items = items[: args.limit]

        manifest_items = []
        for it in items:
            src = src_dir / f"{it['id']}.wav"
            unify(lane, src, dst_dir)
            manifest_items.append({
                "id": it["id"], "audio_ref": f"{it['id']}.wav",
                "ref_text": refs[it["id"]], "status": "ok",
            })
        mf_path = work / f"manifest-{lane}.json"
        mf_path.write_text(json.dumps({"subset": "zh-base", "synthetic": True,
                                       "source": {"name": "p5-v11 cer", "license": "n/a",
                                                  "retrieved_at": time.strftime("%Y-%m-%d")},
                                       "items": manifest_items},
                                      ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        t0 = time.monotonic()
        clips = run_harness(service, harness, work, model_dir, dst_dir, mf_path,
                            work / f"events-{lane}.jsonl", work / f"harness-{lane}.log",
                            args.num_threads)
        dur = time.monotonic() - t0
        by_id = {c["id"]: c for c in clips}

        details = []
        for mi in manifest_items:
            clip = by_id.get(mi["id"])
            hyp = clip.get("final_text", "") if clip else ""
            score = asr_metrics.cer(mi["ref_text"], hyp, digits="keep")
            details.append({
                "id": mi["id"],
                "subset": subsets[mi["id"]],
                "ref": mi["ref_text"], "hyp": hyp,
                "cer": round(score.rate, 4),
                "S": score.substitutions, "D": score.deletions, "I": score.insertions,
                "ref_units": score.ref_units, "transcribe_ms": (clip or {}).get("wall_ms"),
            })
        rates = [d["cer"] for d in details]
        worst = sorted(details, key=lambda d: d["cer"], reverse=True)[:5]
        per_subset = {}
        for s in ("base", "num", "mix", "proper"):
            rs = [d["cer"] for d in details if d["subset"] == s]
            if rs:
                per_subset[s] = {"n": len(rs), "mean": round(statistics.fmean(rs), 4),
                                 "median": round(statistics.median(rs), 4),
                                 "max": max(rs)}
        report = dict(common)
        report.update({
            "candidate": lane,
            "items_evaluated": len(details),
            "cer": {"mean": round(statistics.fmean(rates), 4),
                    "median": round(statistics.median(rates), 4),
                    "p95": round(asr_metrics.percentile(rates, 95), 4),
                    "max": max(rates)},
            "cer_by_subset": per_subset,
            "worst_5": worst,
            "asr_wall_seconds": round(dur, 1),
            "details": details,
        })
        (RAW_DIR / f"cer-{lane}.json").write_text(
            json.dumps(report, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
        summaries[lane] = {"cer": report["cer"], "cer_by_subset": per_subset,
                           "items": len(details), "asr_wall_seconds": round(dur, 1)}
        print(f"{lane}: mean={report['cer']['mean']} median={report['cer']['median']} "
              f"p95={report['cer']['p95']} worst5={[w['id'] for w in worst]} ({dur:.0f}s)")

    summary_name = "cer-style-summary.json" if styles else "cer-summary.json"
    (RAW_DIR / summary_name).write_text(
        json.dumps({"common": common, "candidates": summaries},
                   ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print("wrote", RAW_DIR / summary_name)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
