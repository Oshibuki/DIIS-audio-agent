#!/usr/bin/env python3
"""P5-V11 (#66) MeloTTS second-candidate offline batch (docs/21).

Pipeline, strictly sequential:
  1. locate the unpacked model dir (created by tts-eval-melotts-fetch.sh);
  2. `mix` subset OOV pre-check against lexicon.txt (docs/21 §英文词 OOV 预检);
     the record lands in evidence/tts/raw/melotts-oov-check.json;
  3. compile scripts/acceptance/tts-eval-melotts-synth.cpp against the
     persistent prebuilt sherpa-onnx 1.13.8 C API (same lib the P4 binaries
     DT_RPATH to); the tool is never part of a CI target;
  4. synthesize the full frozen corpus (sid=0, num_threads=1, speed=1.0) to
     <EVAL_ROOT>/melotts/wav/*.wav at native 44.1 kHz;
  5. emit a schema-validated batch manifest (masked paths) like the LtVox one.

Evaluation-only candidate: never wired into the real-time provider path or
TEST-TTS-007 (DEC-P5-006).

Usage:
  npm run eval:tts:melotts -- [--limit N] [--resume] [--num-threads 1]
"""
import argparse
import hashlib
import json
import os
import subprocess
import sys
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CORPUS = REPO_ROOT / "evidence/tts/corpus/tts-eval-corpus.json"
SCHEMA_PATH = REPO_ROOT / "evidence/tts/tts-batch-manifest.schema.json"
SRC = REPO_ROOT / "scripts/acceptance/tts-eval-melotts-synth.cpp"
HEADERS = REPO_ROOT / "native/services/asr/sherpa/include"
EXPECTED_VERSION = "1.13.8"


def model_dir() -> Path:
    env = os.environ.get("DIIS_MELO_MODEL_DIR", "")
    base = Path(env) if env else (
        Path(os.environ.get("XDG_DATA_HOME", str(Path.home() / ".local/share")))
        / "diis" / "models" / "tts" / "vits-melo-tts-zh_en")
    if not (base / "model.onnx").is_file():
        raise SystemExit(f"melo model not found at {base}; run tts-eval-melotts-fetch.sh first")
    return base


def sherpa_lib_dir() -> Path:
    env = os.environ.get("DIIS_SHERPA_LIB_DIR", "")
    if env:
        p = Path(env).expanduser()
    else:
        p = next((c for c in [
            Path.home() / f".pub-cache/hosted/pub.dev/sherpa_onnx_linux-{EXPECTED_VERSION}/linux/x64",
        ] if (c / "libsherpa-onnx-c-api.so").is_file()), Path("none"))
    if not (p / "libsherpa-onnx-c-api.so").is_file():
        raise SystemExit(f"libsherpa-onnx-c-api.so not found under {p}; set DIIS_SHERPA_LIB_DIR")
    return p


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def oov_precheck(melo: Path, corpus: dict, out_repo: Path) -> dict:
    keys = set()
    with (melo / "lexicon.txt").open(encoding="utf-8") as f:
        for line in f:
            if line.strip():
                keys.add(line.split(" ", 1)[0].lower())
    checked, oov = [], []
    for it in corpus["items"]:
        if it["subset"] != "mix":
            continue
        for w in it["en_words"]:
            checked.append({"id": it["id"], "word": w.lower(), "in_lexicon": w.lower() in keys})
            if w.lower() not in keys:
                oov.append({"id": it["id"], "word": w.lower()})
    record = {
        "lexicon": "<MELO_MODEL_DIR>/lexicon.txt",
        "lexicon_sha256": sha256_file(melo / "lexicon.txt"),
        "lexicon_entries": len(keys),
        "words_checked": len(checked),
        "unique_words": len({c["word"] for c in checked}),
        "oov": oov,
        "policy": "docs/21: mix subset was authored against this lexicon; OOV words "
                  "were replaced before freezing (PipeWire etc. never entered the set). "
                  "LtVox letter-spelling fallback for out-of-lexicon English is disclosed in the report.",
        "checked_on": time.strftime("%Y-%m-%d"),
    }
    out_repo.mkdir(parents=True, exist_ok=True)
    (out_repo / "melotts-oov-check.json").write_text(
        json.dumps(record, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
        encoding="utf-8")
    return record


def build_tool(lib_dir: Path) -> Path:
    out = REPO_ROOT / "build/melotts-synth/diis-melo-tts-synth"
    out.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        "g++", "-O2", "-std=c++17", f"-I{HEADERS}",
        str(SRC), "-o", str(out),
        f"-L{lib_dir}", "-lsherpa-onnx-c-api",
        f"-Wl,-rpath,{lib_dir}", "-Wl,--disable-new-dtags",
    ]
    subprocess.run(cmd, check=True)
    return out


def main(argv) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--num-threads", type=int, default=1)
    ap.add_argument("--resume", action="store_true")
    ap.add_argument("--eval-root", default=None)
    ap.add_argument("--out-repo", default=str(REPO_ROOT / "evidence/tts/raw"))
    ap.add_argument("--skip-oov", action="store_true", help="debug only")
    args = ap.parse_args(argv)

    corpus = json.loads(CORPUS.read_text(encoding="utf-8"))
    joined = "\n".join(f"{it['id']}\t{it['subset']}\t{it['text']}" for it in corpus["items"])
    if hashlib.sha256(joined.encode("utf-8")).hexdigest() != corpus["corpus_sha256"]:
        raise SystemExit("corpus sha256 mismatch")
    melo = model_dir()
    root = Path(args.eval_root or os.environ.get(
        "DIIS_TTS_EVAL_ROOT",
        str(Path(os.environ.get("XDG_DATA_HOME", str(Path.home() / ".local/share")))
            / "diis" / "eval" / "tts-p5-v11"))).expanduser().resolve()
    out_repo = Path(args.out_repo)

    if not args.skip_oov:
        oov = oov_precheck(melo, corpus, out_repo)
        print(f"OOV pre-check: {oov['words_checked']} mix words, "
              f"unique {oov['unique_words']}, OOV {len(oov['oov'])}")
        if oov["oov"]:
            print(f"FAIL: unfrozen mix OOVs present: {oov['oov']}", file=sys.stderr)
            return 1

    items_src = corpus["items"][: args.limit] if args.limit else corpus["items"]
    work = root / "melotts" / "work"
    work.mkdir(parents=True, exist_ok=True)
    text_file = work / "texts.tsv"
    manifest_path = out_repo / "melotts-batch.json"

    previous = {}
    if args.resume and manifest_path.is_file():
        prev = json.loads(manifest_path.read_text(encoding="utf-8"))
        for it in prev.get("items", []):
            previous[it["id"]] = it
    todo = []
    for it in items_src:
        wav_path = root / "melotts" / "wav" / f"{it['id']}.wav"
        old = previous.get(it["id"])
        if old and old.get("status") == "ok" and wav_path.is_file() \
                and sha256_file(wav_path) == old["sha256"]:
            continue
        todo.append(it)

    tool = build_tool(sherpa_lib_dir())
    wav_dir = root / "melotts" / "wav"
    wav_dir.mkdir(parents=True, exist_ok=True)
    jsonl = work / "synth.jsonl"
    t0 = time.monotonic()
    if todo:
        text_file.write_text(
            "".join(f"{it['id']}\t{it['text']}\n" for it in todo), encoding="utf-8")
        proc = subprocess.run(
            [str(tool), "--model-dir", str(melo), "--text-file", str(text_file),
             "--out-dir", str(wav_dir), "--jsonl", str(jsonl),
             "--num-threads", str(args.num_threads)],
            capture_output=True, text=True, timeout=7200,
        )
        wall_s = time.monotonic() - t0
        if proc.returncode != 0:
            print(proc.stdout[-2000:], proc.stderr[-2000:], file=sys.stderr)
            raise SystemExit(f"melotts synth tool failed rc={proc.returncode}")
    else:
        wall_s = 0.0

    results = {}
    if jsonl.is_file() and todo:
        for line in jsonl.read_text(encoding="utf-8").splitlines():
            try:
                rec = json.loads(line)
            except json.JSONDecodeError:
                continue
            results[rec["id"]] = rec

    items = []
    for src_it in items_src:
        old = previous.get(src_it["id"])
        wav_path = wav_dir / f"{src_it['id']}.wav"
        if old and old.get("status") == "ok" and wav_path.is_file() \
                and sha256_file(wav_path) == old["sha256"]:
            items.append(old)
            continue
        rec = results.get(src_it["id"])
        entry = {
            "id": src_it["id"], "subset": src_it["subset"],
            "wav_ref": f"<EVAL_ROOT>/melotts/wav/{src_it['id']}.wav",
            "sha256": "0" * 64, "bytes": 0, "samples": 0, "sample_rate": 44100,
            "channels": 1, "format": "s16le", "duration_ms": 0, "synth_ms": 0.0,
        }
        if rec and rec.get("status") == "ok" and wav_path.is_file():
            entry.update({
                "status": "ok",
                "sha256": sha256_file(wav_path),
                "bytes": wav_path.stat().st_size,
                "samples": int(rec["samples"]),
                "sample_rate": int(rec["sample_rate"]),
                "duration_ms": round(int(rec["samples"]) * 1000 / int(rec["sample_rate"])),
                "synth_ms": float(rec["synth_ms"]),
                "rc": 0,
            })
        else:
            entry.update({"status": "failed", "wav_ref": f"missing:{src_it['id']}",
                          "error": (rec or {}).get("status", "no record")})
        items.append(entry)

    ok = [it for it in items if it["status"] == "ok"]
    audio_s = sum(it["duration_ms"] for it in ok) / 1000.0
    synth_s = sum(it["synth_ms"] for it in ok) / 1000.0
    lex_sha = sha256_file(melo / "lexicon.txt")
    manifest = {
        "candidate": "melotts",
        "corpus_sha256": corpus["corpus_sha256"],
        "generated_on": time.strftime("%Y-%m-%d"),
        "rtf_mode": "offline",
        "tool": {
            "name": "diis-melo-tts-synth (sherpa-onnx C API OfflineTts, evaluation-only tool)",
            "version": EXPECTED_VERSION,
            "binary_sha256": sha256_file(tool),
        },
        "weights": [
            {"name": "model.onnx", "path_ref": "<MELO_MODEL_DIR>/model.onnx",
             "sha256": sha256_file(melo / "model.onnx"),
             "bytes": (melo / "model.onnx").stat().st_size},
            {"name": "lexicon.txt", "path_ref": "<MELO_MODEL_DIR>/lexicon.txt",
             "sha256": lex_sha, "bytes": (melo / "lexicon.txt").stat().st_size},
            {"name": "tokens.txt", "path_ref": "<MELO_MODEL_DIR>/tokens.txt",
             "sha256": sha256_file(melo / "tokens.txt"),
             "bytes": (melo / "tokens.txt").stat().st_size},
        ],
        "params": {
            "sid": 0, "num_threads": args.num_threads, "speed": 1.0,
            "sample_rate": 44100, "channels": 1, "format": "s16le",
            "lexicon_sha256": lex_sha,
            "license": "MIT (MyShell.ai MeloTTS, package LICENSE kept on disk)",
            "source_url": "https://github.com/k2-fsa/sherpa-onnx/releases/download/"
                          "tts-models/vits-melo-tts-zh_en.tar.bz2",
        },
        "items": items,
        "summary": {
            "total": len(items), "ok": len(ok), "failed": len(items) - len(ok),
            "audio_seconds": round(audio_s, 3), "synth_seconds": round(synth_s, 3),
            "mean_rtf": round(synth_s / audio_s, 5) if audio_s else None,
        },
        "notes": "offline second candidate (DEC-P5-006): not part of the real-time "
                 "provider path; rule FSTs not applied (frozen corpus has no Arabic digits); "
                 "num_threads=" + str(args.num_threads) + " (docs/21 comparable-load note).",
    }
    import jsonschema
    schema = json.loads(SCHEMA_PATH.read_text(encoding="utf-8"))
    jsonschema.Draft202012Validator.check_schema(schema)
    jsonschema.Draft202012Validator(schema).validate(manifest)
    manifest_path.write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
        encoding="utf-8")
    print(f"melotts batch: ok={len(ok)}/{len(items)} audio={audio_s:.0f}s "
          f"synth={synth_s:.0f}s mean_rtf={manifest['summary']['mean_rtf']} "
          f"wall={wall_s:.0f}s -> {manifest_path}")
    return 0 if len(ok) == len(items) else 1


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
