#!/usr/bin/env python3
"""P4-V10 (#52): second-candidate (Paraformer-zh int8, non-streaming) comparison.

Same four manifests, same reference text, same asr_normalize.py / asr_metrics.py
as the primary candidate (V9). Streaming-only metrics are reported as
N/A (non-streaming) and explicitly flagged as not comparable head-to-head.

Usage:
  python asr_paraformer_compare.py --model DIR --out evidence/asr/raw/EV-ASR-020-summary.json
"""
import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import asr_metrics
import asr_normalize

REPO_ROOT = Path(__file__).resolve().parents[2]
RAW = REPO_ROOT / "evidence" / "asr" / "raw"
CORPUS = REPO_ROOT / "evidence" / "asr" / "corpus"
RUNNER = REPO_ROOT / "build" / "native-sherpa" / "services" / "asr" / "diis-asr-offline"
CV_AUDIO = Path.home() / "chotu_eval" / "clean" / "audio"
AUDIO_ROOT = Path.home() / "chotu_eval" / "diis_asr_corpus"

SUBSETS = [
    ("zh-base", "keep", "human"),
    ("zh-num", "hanzi", "synthetic"),
    ("zh-mix", "keep", "synthetic"),
    ("zh-proper", "keep", "human"),
]


def run_offline(subset: str, model_dir: Path, digits: str) -> tuple:
    manifest = CORPUS / f"{subset}.json"
    refs = {it["id"]: it["ref_text"]
            for it in json.loads(manifest.read_text(encoding="utf-8"))["items"]}
    # intermediate per-clip jsonl lives in a temp dir and is always removed,
    # even if the runner or scoring raises (CODING_STANDARDS §4).
    with tempfile.TemporaryDirectory(prefix="diis-paraformer-") as tmp:
        out = Path(tmp) / f"{subset}.jsonl"
        cmd = [str(RUNNER), "--manifest", str(manifest),
               "--model", str(model_dir / "model.int8.onnx"),
               "--tokens", str(model_dir / "tokens.txt"),
               "--num-threads", "2", "--wav-root", str(AUDIO_ROOT),
               "--cv-audio-dir", str(CV_AUDIO), "--out", str(out)]
        proc = subprocess.run(["env", "-u", "LD_LIBRARY_PATH"] + cmd,
                              cwd=str(REPO_ROOT), capture_output=True, text=True)
        if proc.returncode != 0:
            raise RuntimeError(f"offline runner failed for {subset}: {proc.stderr[-2000:]}")
        rows = [json.loads(l) for l in out.read_text(encoding="utf-8").splitlines() if l.strip()]
    # score only clips the runner actually decoded; blocked ones stay counted below
    clips = [r for r in rows if not r.get("blocked")]
    s = d = ins = n = 0
    per_clip = []
    for c in clips:
        score = asr_metrics.cer(refs[c["id"]], c["text"], digits)
        s += score.substitutions
        d += score.deletions
        ins += score.insertions
        n += score.ref_units
        per_clip.append({"id": c["id"], "cer": round(score.rate, 5),
                         "ref": refs[c["id"]], "hyp": c["text"],
                         "decode_ms": c.get("decode_ms"), "audio_ms": c.get("audio_ms")})
    metaline = [l for l in proc.stderr.splitlines() if l.startswith("OFFLINE_SUMMARY")]
    decode_s = sum(c.get("decode_ms") or 0 for c in clips) / 1000.0
    audio_s = sum(c.get("audio_ms") or 0 for c in clips) / 1000.0
    return {
        "subset": subset, "digits": digits,
        "items": len(refs), "clips_ok": len(clips),
        "clips_blocked": sum(1 for r in rows if r.get("blocked")),
        "cer_micro": round((s + d + ins) / n, 5) if n else None,
        "cer_S": s, "cer_D": d, "cer_I": ins, "cer_N": n,
        "cer_per_clip": asr_metrics.summarize([p["cer"] for p in per_clip]),
        "worst_clips": sorted(per_clip, key=lambda p: -p["cer"])[:3],
        "runner_line": (metaline[-1].replace(str(model_dir), "<MODEL_DIR>")
                        if metaline else ""),
        "runner_seconds": round(decode_s, 3),
        "audio_seconds": round(audio_s, 3),
        "rtf_offline_diagnostic": round(decode_s / audio_s, 5) if audio_s else None,
        "streaming_metrics": "N/A (non-streaming)",
        "normalizer_sha256": asr_normalize.script_sha256(),
    }, per_clip


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--model", type=Path, required=True)
    ap.add_argument("--out", type=Path, default=RAW / "EV-ASR-020-summary.json")
    args = ap.parse_args(argv)
    if not (args.model / "model.int8.onnx").is_file():
        raise SystemExit(f"missing model.int8.onnx under {args.model}")
    prim = json.loads((RAW / "EV-ASR-011-summary.json").read_text(encoding="utf-8"))
    primary = {r["subset"]: r for r in prim["subsets"]}
    rows = []
    for subset, digits, label in SUBSETS:
        r, per_clip = run_offline(subset, args.model, digits)
        r["label"] = label
        r["primary_cer_micro"] = primary[subset]["cer_micro"]
        r["delta_vs_primary"] = (
            round(r["cer_micro"] - primary[subset]["cer_micro"], 5)
            if r["cer_micro"] is not None and primary[subset]["cer_micro"] is not None else None
        )
        rows.append(r)
        # per-clip hypotheses (text only, no audio) kept in a committed JSON
        (RAW / f"EV-ASR-020-{subset}-clips.json").write_text(
            json.dumps({"subset": subset, "digits": digits,
                        "candidate": "Paraformer-zh int8 (non-streaming)",
                        "ref_from": f"evidence/asr/corpus/{subset}.json",
                        "normalizer_sha256": r["normalizer_sha256"],
                        "clips": per_clip},
                       ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(f"{subset:10s} CER={r['cer_micro']} primary={r['primary_cer_micro']} "
              f"delta={r['delta_vs_primary']} ok={r['clips_ok']}/{r['items']}")
    payload = {
        "contract": "docs/19",
        "candidate": {
            "name": "Paraformer-zh int8 (FunASR, non-streaming)",
            "model_dir_ref": "本机持久盘 funasr-paraformer-zh/int8（不写死用户名路径，ADR-016）",
            "model_file": "model.int8.onnx",
            "model_sha256": sha256_file(args.model / "model.int8.onnx"),
            "tokens": "tokens.txt",
            "tokens_sha256": sha256_file(args.model / "tokens.txt"),
            "runtime": "sherpa-onnx 1.13.8 offline recognizer + ORT 1.28.2 (same stack as primary)",
            "license": "Apache-2.0 (FunASR / paraformer-zh), non-commercial research project boundary per ADR-010",
            "streaming": False,
            "runner": "build/native-sherpa/services/asr/diis-asr-offline (native/services/asr/cli/asr_offline.cpp)",
            "num_threads": 2,
        },
        "primary": {
            "name": "sherpa-onnx streaming Zipformer bilingual-zh-en-int8",
            "evidence": "EV-ASR-011-summary.json",
        },
        "comparable": "CER only (same manifests, same reference text, same normalizer). "
                      "Streaming metrics (first-partial latency, partial position, RTF-under-streaming, "
                      "final uniqueness) are N/A (non-streaming) and must not be compared head-to-head.",
        "normalizer_sha256": asr_normalize.script_sha256(),
        "subsets": rows,
    }
    args.out.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
