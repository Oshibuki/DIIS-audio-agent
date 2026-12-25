#!/usr/bin/env python3
"""P4-V9 (#51): aggregate four-subset E4 raw outputs into frozen-contract metrics.

Reads per-run artifacts produced by asr_e4_run.sh (CLIP_JSON lines in stdout,
<evidence-id>-metrics.json, <evidence-id>-cpu.json) plus the committed manifests,
and computes the docs/19 tables using asr_metrics.py functions only (never an
inline second implementation of any metric).

Usage:
  python asr_e4_report.py --run zh-base=EV-ASR-016=keep \
      --run zh-num=EV-ASR-017=hanzi --run zh-mix=EV-ASR-018=keep \
      --run zh-proper=EV-ASR-019=keep --out evidence/asr/raw/EV-ASR-011-summary.json
"""
import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import asr_metrics
import asr_normalize

REPO_ROOT = Path(__file__).resolve().parents[2]
RAW_DIR = REPO_ROOT / "evidence" / "asr" / "raw"
CORPUS_DIR = REPO_ROOT / "evidence" / "asr" / "corpus"


def load_jsonl(path: Path):
    return [json.loads(l) for l in path.read_text(encoding="utf-8").splitlines() if l.strip()]


def clips_from_stdout(path: Path):
    out = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("CLIP_JSON "):
            out.append(json.loads(line[len("CLIP_JSON "):]))
    return out


def aggregate_run(subset: str, evidence_id: str, digits: str) -> dict:
    manifest = json.loads((CORPUS_DIR / f"{subset}.json").read_text(encoding="utf-8"))
    refs = {it["id"]: it["ref_text"] for it in manifest["items"]}
    clips = clips_from_stdout(RAW_DIR / f"{evidence_id}.stdout.txt")
    events = load_jsonl(RAW_DIR / f"{evidence_id}-events.jsonl")
    metrics = json.loads((RAW_DIR / f"{evidence_id}-metrics.json").read_text(encoding="utf-8"))
    cpu = json.loads((RAW_DIR / f"{evidence_id}-cpu.json").read_text(encoding="utf-8"))

    cer_rows = []
    terminal_ok = 0
    final_count = 0
    error_count = 0
    finalize_timeout = 0
    partial_covered = 0
    first_partial_before_end = 0
    partial_latencies = []
    first_partial_rel = []
    finals = {}
    for c in clips:
        uid = c["id"]
        if c.get("blocked"):
            continue
        hyp = c.get("final_text", "")
        finals[uid] = hyp
        score = asr_metrics.cer(refs[uid], hyp, digits)
        cer_rows.append((uid, score, refs[uid], hyp))
        fin = int(c.get("final_events", 0))
        err = int(c.get("error_events", 0))
        final_count += fin
        error_count += err
        if fin + err == 1 and fin == 1 and err == 0:
            terminal_ok += 1
        finalize_timeout += int(c.get("service_finalize_timeout_count", 0))
        partials = int(c.get("partial_events", 0))
        if partials >= 1:
            partial_covered += 1
        fp = c.get("first_partial_t_ms", -1)
        if isinstance(fp, (int, float)) and fp >= 0:
            partial_latencies.append(fp)
        rel = c.get("first_partial_rel_ms", -1)
        if isinstance(rel, (int, float)):
            first_partial_rel.append(rel)
        if c.get("first_partial_before_audio_end"):
            first_partial_before_end += 1

    n_items = len(refs)
    s = sum(r[1].substitutions for r in cer_rows)
    d = sum(r[1].deletions for r in cer_rows)
    i = sum(r[1].insertions for r in cer_rows)
    n = sum(r[1].ref_units for r in cer_rows)
    cer_micro = (s + d + i) / n if n else None

    return {
        "subset": subset,
        "evidence_id_run": evidence_id,
        "label": "human" if not manifest["synthetic"] else "synthetic",
        "license": manifest["source"]["license"],
        "source_name": manifest["source"]["name"],
        "digits": digits,
        "items": n_items,
        "clips_ok": len(cer_rows),
        "clips_blocked": sum(1 for c in clips if c.get("blocked")),
        "cer_micro": round(cer_micro, 5) if cer_micro is not None else None,
        "cer_S": s, "cer_D": d, "cer_I": i, "cer_N": n,
        "cer_per_clip": asr_metrics.summarize([r[1].rate for r in cer_rows]),
        "worst_clips": [
            {"id": uid, "cer": round(score.rate, 4), "ref": ref, "hyp": hyp}
            for uid, score, ref, hyp in sorted(cer_rows, key=lambda x: -x[1].rate)[:3]
        ],
        "partial_coverage": partial_covered,
        "first_partial_latency_ms": asr_metrics.summarize(partial_latencies),
        "first_partial_before_audio_end": first_partial_before_end,
        "first_partial_rel_ms": asr_metrics.summarize(first_partial_rel),
        "terminal_unique_ok": terminal_ok,
        "final_events": final_count,
        "error_events": error_count,
        "finalize_timeout_count": finalize_timeout,
        "crosstalk": metrics["crosstalk"],
        "final_uniqueness": metrics["final_uniqueness"],
        "first_char_retention": asr_metrics.first_char_retention(refs, finals, digits),
        "rtf": cpu["rtf"],
        "rtf_mode": cpu["rtf_mode"],
        "cpu_seconds": cpu["cpu_seconds"],
        "audio_seconds": cpu["audio_seconds"],
        "num_threads": cpu["num_threads"],
        "normalizer_sha256": asr_normalize.script_sha256(),
    }


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--run", action="append", required=True,
                    help="subset=evidence_id=digits, repeatable")
    ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args(argv)
    runs = []
    for spec in args.run:
        subset, evid, digits = spec.split("=")
        runs.append(aggregate_run(subset, evid, digits))
    payload = {
        "contract": "docs/19",
        "engine": "sherpa-onnx 1.13.8 streaming Zipformer bilingual-zh-en-int8",
        "subsets": runs,
    }
    args.out.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    for r in runs:
        print(f"{r['subset']:10s} label={r['label']:9s} items={r['items']:3d} "
              f"CER={r['cer_micro']} lat_p50={r['first_partial_latency_ms']['p50']} "
              f"lat_p95={r['first_partial_latency_ms']['p95']} RTF={r['rtf']} "
              f"terminal_ok={r['terminal_unique_ok']} errs={r['error_events']} "
              f"timeout={r['finalize_timeout_count']} crosstalk={r['crosstalk']}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
