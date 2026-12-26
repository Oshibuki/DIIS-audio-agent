#!/usr/bin/env python3
"""P5-V11 (#66) committed-evidence verifier.

Runs entirely inside the repo (no model/audio needed):
  * the corpus manifest must byte-reproduce from the builder script;
  * every committed evidence JSON manifest that has a schema must validate
    against evidence/tts/*.schema.json (draft 2020-12);
  * cross-checks: corpus sha256 recomputed, batch item counts agree with
    summaries, all batches cite the same corpus sha256, blind-pack manifest
    self-consistency (sample counts, per-subset balance, code uniqueness).

Usage: npm run eval:tts:verify   (also runnable without audio artifacts)
"""
import hashlib
import json
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CORPUS = REPO_ROOT / "evidence/tts/corpus/tts-eval-corpus.json"
RAW = REPO_ROOT / "evidence/tts/raw"
sys.path.insert(0, str(REPO_ROOT / "scripts" / "acceptance"))

fails = []


def check(name: str, ok: bool, detail: str = "") -> None:
    print(f"{'PASS' if ok else 'FAIL'} {name} {detail}")
    if not ok:
        fails.append(name)


def load(path: Path):
    return json.loads(path.read_text(encoding="utf-8"))


def main() -> int:
    import jsonschema

    corpus_schema = load(REPO_ROOT / "evidence/tts/tts-corpus-manifest.schema.json")
    batch_schema = load(REPO_ROOT / "evidence/tts/tts-batch-manifest.schema.json")
    jsonschema.Draft202012Validator.check_schema(corpus_schema)
    jsonschema.Draft202012Validator.check_schema(batch_schema)

    # 1. corpus reproducibility (builder must regenerate byte-identical file)
    proc = subprocess.run(
        [sys.executable, str(REPO_ROOT / "scripts/acceptance/tts-eval-build-corpus.py"),
         "--check"],
        capture_output=True, text=True)
    check("tts-corpus-byte-reproducible", proc.returncode == 0, proc.stdout.strip()[:120])

    corpus = load(CORPUS)
    check("tts-corpus-schema",
          jsonschema.Draft202012Validator(corpus_schema).is_valid(corpus))
    joined = "\n".join(f"{it['id']}\t{it['subset']}\t{it['text']}" for it in corpus["items"])
    digest = hashlib.sha256(joined.encode("utf-8")).hexdigest()
    check("tts-corpus-sha256-recomputed", digest == corpus["corpus_sha256"], digest[:16])

    # 2. batch manifests (P2-11 fix round: the style 0/2/3 scan lanes and the
    # service-exit 24k/48k matrix lanes validate under the same schema too)
    batches = {}
    lane_names = sorted(p.name for p in RAW.glob("ltvox-*-style*-batch.json")) + sorted(
        p.name for p in RAW.glob("ltvox-*-svc*-batch.json"))
    for name in ("ltvox-01-batch.json", "ltvox-02-batch.json", "ltvox-03-batch.json",
                 "melotts-batch.json", *lane_names):
        path = RAW / name
        if not path.is_file():
            check(f"tts-batch-{name}", False, "missing")
            continue  # (lane manifests exist only once their scans ran)
        batch = load(path)
        valid = jsonschema.Draft202012Validator(batch_schema).is_valid(batch)
        errors = "" if valid else next(iter(
            jsonschema.Draft202012Validator(batch_schema).iter_errors(batch))).message[:140]
        check(f"tts-batch-schema-{name}", valid, errors)
        if valid:
            batches[name] = batch
        ok = sum(1 for it in batch["items"] if it["status"] == "ok")
        check(f"tts-batch-summary-{name}",
              ok == batch["summary"]["ok"]
              and len(batch["items"]) == batch["summary"]["total"],
              f"ok={ok}")
        check(f"tts-batch-corpus-sha-{name}",
              batch["corpus_sha256"] == corpus["corpus_sha256"])

    # 3. blind pack manifest self-consistency
    bp_path = RAW / "blind-pack-manifest.json"
    if bp_path.is_file():
        bp = load(bp_path)
        codes = bp["codes"]
        check("tts-blindpack-codes-unique", len(set(codes)) == len(codes), f"n={len(codes)}")
        check("tts-blindpack-balance",
              sum(bp["per_subset"].values()) == bp["baseline_texts"]
              and all(8 <= v <= 10 for v in bp["per_subset"].values())
              and bp["samples"] == bp["baseline_texts"] * len(bp["candidates"]),
              json.dumps(bp["per_subset"], sort_keys=True))
        check("tts-blindpack-corpus-sha", bp["corpus_sha256"] == corpus["corpus_sha256"])
        if "corpus_sha256" in json.loads((RAW / "loudnorm-stats.json").read_text(
                encoding="utf-8")):
            ln = load(RAW / "loudnorm-stats.json")
            check("tts-loudnorm-corpus-sha",
                  ln["corpus_sha256"] == corpus["corpus_sha256"])
    else:
        check("tts-blindpack-present", False, "missing")

    # 4. CER reports reference the same corpus + normalizer
    cer_sum = RAW / "cer-summary.json"
    if cer_sum.is_file():
        cs = load(cer_sum)
        check("tts-cer-corpus-sha", cs["common"]["corpus_sha256"] == corpus["corpus_sha256"])
        check("tts-cer-normalizer-recorded",
              len(cs["common"]["scoring"]["normalizer_sha256"]) == 64)
    else:
        check("tts-cer-summary-present", False, "missing")

    # 4b. Style-scan CER summary (#67 补跑): same corpus/normalizer, 9 lanes × 120
    style_sum = RAW / "cer-style-summary.json"
    if style_sum.is_file():
        ss = load(style_sum)
        check("tts-cer-style-corpus-sha",
              ss["common"]["corpus_sha256"] == corpus["corpus_sha256"])
        check("tts-cer-style-normalizer-recorded",
              len(ss["common"]["scoring"]["normalizer_sha256"]) == 64)
        lanes = sorted(ss["candidates"])
        expect = sorted(f"{v}-style{s}" for v in ("ltvox-01", "ltvox-02", "ltvox-03")
                        for s in ("0", "2", "3"))
        check("tts-cer-style-lanes-complete", lanes == expect, f"lanes={len(lanes)}")
        check("tts-cer-style-items-120",
              all(ss["candidates"][l]["items"] == 120 for l in lanes))

    print("TOTAL_FAIL", len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())
