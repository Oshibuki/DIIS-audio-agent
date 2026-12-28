#!/usr/bin/env python3
"""P5-V11 (#66) LtVox offline synthesis batch (docs/21 主候选音质矩阵).

Drives the accepted `diis-ltvox-selfcheck` CLI seam (issue #60 / EV-TTS-001)
one process per sentence, sequentially (no parallel engines, docs/21 运行隔离):
  * three voices ltvox-01..03, primary style=1, full 120-sentence corpus;
  * raw 16 kHz mono s16le PCM -> WAV on persistent disk OUTSIDE the repo
    (<EVAL_ROOT>/ltvox/wav/<voice_id>/<id>.wav); audio never enters git;
  * per-batch manifest validated against evidence/tts/tts-batch-manifest.schema.json
    and committed (masked paths) under evidence/tts/raw/;
  * model weights pinned: git HEAD of the read-only upstream checkout plus the
    SHA-256 and magic of every blob; no training, no fine-tuning.

This is the offline evaluation lane (rtf_mode=offline). It deliberately does
NOT carry any TEST-TTS-* acceptance verdict (real-time first-packet metrics
belong to the E4 slices #63-#65).

Style lanes (docs/21 §合成参数矩阵, P2-11): style=1 is the PRIMARY lane and keeps
the layout committed under P5-V11 (`ltvox/wav/<voice_id>/<id>.wav`,
manifest `ltvox-<nn>-batch.json`). Any other style runs in a dedicated
`style<N>` lane (`ltvox/wav/<voice_id>/style<N>/<id>.wav`, manifest
`ltvox-<nn>-style<N>-batch.json`) so scans never overwrite primary evidence.

Usage (from the repo root, via npm):
  npm run eval:tts:ltvox -- [--voices ltvox-01,ltvox-02,ltvox-03] [--style 1]
                            [--limit N] [--resume] [--eval-root DIR]
"""
import argparse
import hashlib
import json
import os
import re
import subprocess
import sys
import time
import wave
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CORPUS_DEFAULT = REPO_ROOT / "evidence/tts/corpus/tts-eval-corpus.json"
SCHEMA_PATH = REPO_ROOT / "evidence/tts/tts-batch-manifest.schema.json"
SELF_CHECK_DEFAULT = "build/native-ltvox/services/tts-ltvox/selfcheck/diis-ltvox-selfcheck"
LTVOX_PIN = "811d669b07eebcf96c9ad2b72fa022823eeef1c5"
VOICES = {"ltvox-01": 1, "ltvox-02": 2, "ltvox-03": 3}
SAMPLE_RATE = 16000

_RESULT_RE = re.compile(
    r"voice=(?P<voice>\d) style=(?P<style>\d) rc=(?P<rc>-?\d+) "
    r"sink_calls=(?P<sink>\d+) samples=(?P<samples>\d+) bytes=(?P<bytes>\d+) "
    r"pcm=(?P<pcm>\S+) samples_eq=(?P<eq>\d)"
)


def eval_root(cli: str | None) -> Path:
    raw = cli or os.environ.get(
        "DIIS_TTS_EVAL_ROOT",
        str(Path(os.environ.get("XDG_DATA_HOME", str(Path.home() / ".local/share")))
            / "diis" / "eval" / "tts-p5-v11"),
    )
    p = Path(raw).expanduser().resolve()
    if str(p).startswith(("/tmp/", "/var/tmp/")):
        raise SystemExit(f"eval root must be persistent, not under tmp: {p}")
    return p


def find_upstream() -> Path:
    env = os.environ.get("LTVOX_UPSTREAM_DIR", "")
    cands = [Path(env)] if env else [
        p for p in sorted(Path.home().glob(
            "WorkBuddy/spaces/*/ltvox-personal-voice/source/ltvox-esp32c3"))
    ]
    for c in cands:
        if (c / "models" / "u16" / "acoustic.shared").is_file():
            return c
    raise SystemExit("LtVox upstream not found; set LTVOX_UPSTREAM_DIR")


def upstream_head(upstream: Path) -> str:
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    env["GIT_OPTIONAL_LOCKS"] = "0"
    out = subprocess.run(
        ["git", "-C", str(upstream), "rev-parse", "HEAD"],
        capture_output=True, text=True, env=env, check=True,
    )
    return out.stdout.strip()


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def magic(path: Path, n: int = 8) -> str:
    with path.open("rb") as f:
        return f.read(n).decode("ascii", errors="replace").rstrip("\x00")


def record_weights(upstream: Path) -> list:
    models = upstream / "models"
    blobs = [
        ("acoustic.shared", models / "u16" / "acoustic.shared"),
        ("vocoder16.bin", models / "u16" / "vocoder16.bin"),
        ("speech16.lex", models / "speech16.lex"),
        ("01.spk", models / "u16" / "01.spk"),
        ("02.spk", models / "u16" / "02.spk"),
        ("03.spk", models / "u16" / "03.spk"),
    ]
    out = []
    for name, p in blobs:
        if not p.is_file():
            raise SystemExit(f"missing weight blob: <UPSTREAM_DIR>/models/{name}")
        out.append({
            "name": name,
            "path_ref": f"<UPSTREAM_DIR>/models/{p.relative_to(models)}",
            "sha256": sha256_file(p),
            "bytes": p.stat().st_size,
            "magic": magic(p),
        })
    return out


def raw_to_wav(raw: Path, wav_path: Path) -> tuple:
    pcm = raw.read_bytes()
    wav_path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(wav_path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SAMPLE_RATE)
        w.writeframes(pcm)
    return len(pcm) // 2, sha256_file(wav_path)


def load_corpus(path: Path) -> dict:
    manifest = json.loads(path.read_text(encoding="utf-8"))
    joined = "\n".join(
        f"{it['id']}\t{it['subset']}\t{it['text']}" for it in manifest["items"])
    digest = hashlib.sha256(joined.encode("utf-8")).hexdigest()
    if digest != manifest.get("corpus_sha256"):
        raise SystemExit(f"corpus sha256 mismatch: {digest} != recorded")
    return manifest


def validate_manifest(manifest: dict) -> None:
    try:
        import jsonschema
    except ImportError:
        raise SystemExit("jsonschema missing: run this driver with the repo .venv python")
    schema = json.loads(SCHEMA_PATH.read_text(encoding="utf-8"))
    jsonschema.Draft202012Validator.check_schema(schema)
    jsonschema.Draft202012Validator(schema).validate(manifest)


def synth_one(selfcheck: Path, model_dir: Path, raw_dir: Path, voice_no: int,
              style: int, text: str, item_id: str) -> tuple:
    prefix = raw_dir / f"{item_id}-v{voice_no}"
    t0 = time.monotonic()
    proc = subprocess.run(
        [str(selfcheck), "--model-dir", str(model_dir), "--out-prefix", str(prefix),
         "--voice", str(voice_no), "--style", str(style), "--text", text],
        capture_output=True, text=True, timeout=180,
    )
    ms = (time.monotonic() - t0) * 1000.0
    m = None
    for line in proc.stdout.splitlines():
        mm = _RESULT_RE.search(line)
        if mm:
            m = mm
            break
    return proc, m, ms, prefix


def main(argv) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--corpus", default=str(CORPUS_DEFAULT))
    ap.add_argument("--selfcheck", default=str(REPO_ROOT / SELF_CHECK_DEFAULT))
    ap.add_argument("--voices", default="ltvox-01,ltvox-02,ltvox-03")
    ap.add_argument("--style", type=int, default=1)
    ap.add_argument("--limit", type=int, default=0, help="smoke: first N sentences")
    ap.add_argument("--resume", action="store_true",
                    help="reuse committed ok items whose WAV still matches sha256")
    ap.add_argument("--eval-root", default=None)
    ap.add_argument("--out-repo", default=str(REPO_ROOT / "evidence/tts/raw"))
    args = ap.parse_args(argv)

    if not 0 <= args.style <= 3:
        raise SystemExit("style must be 0..3")
    corpus = load_corpus(Path(args.corpus))
    selfcheck = Path(args.selfcheck)
    if not selfcheck.is_file():
        raise SystemExit(f"selfcheck binary missing: {selfcheck}; run npm run test:ltvox:target build first")
    upstream = find_upstream()
    head = upstream_head(upstream)
    if head != LTVOX_PIN:
        raise SystemExit(f"upstream HEAD {head} != pin {LTVOX_PIN}; refuse to batch")
    root = eval_root(args.eval_root)
    raw_dir = root / "ltvox" / "raw"
    raw_dir.mkdir(parents=True, exist_ok=True)
    # Primary style keeps the committed P5-V11 layout; other styles get their
    # own lane (P2-11 full style 0-3 scan must not touch style1 evidence).
    lane = "" if args.style == 1 else f"style{args.style}"
    lane_suffix = f"-{lane}" if lane else ""
    weights = record_weights(upstream)
    binary_sha = sha256_file(selfcheck)
    items_src = corpus["items"][: args.limit] if args.limit else corpus["items"]
    out_repo = Path(args.out_repo)
    out_repo.mkdir(parents=True, exist_ok=True)

    voice_list = [v for v in args.voices.split(",") if v]
    unknown = [v for v in voice_list if v not in VOICES]
    if unknown:
        raise SystemExit(f"unknown voice ids: {unknown}")

    run_index = {
        "corpus_sha256": corpus["corpus_sha256"],
        "style": args.style,
        "voices": {},
        "generated_on": time.strftime("%Y-%m-%d"),
    }
    t_start = time.monotonic()
    total = len(voice_list) * len(items_src)
    done = 0
    for voice_id in voice_list:
        voice_no = VOICES[voice_id]
        manifest_path = out_repo / f"ltvox-{voice_id.split('-')[1]}{lane_suffix}-batch.json"
        previous = {}
        if args.resume and manifest_path.is_file():
            prev = json.loads(manifest_path.read_text(encoding="utf-8"))
            for it in prev.get("items", []):
                previous[it["id"]] = it
        items = []
        for src in items_src:
            done += 1
            wav_dir = (root / "ltvox" / "wav" / voice_id / lane
                       if lane else root / "ltvox" / "wav" / voice_id)
            wav_path = wav_dir / f"{src['id']}.wav"
            old = previous.get(src["id"])
            if (old and old.get("status") == "ok" and wav_path.is_file()
                    and sha256_file(wav_path) == old["sha256"]):
                items.append(old)
                continue
            proc, m, ms, prefix = synth_one(
                selfcheck, upstream / "models", raw_dir, voice_no, args.style,
                src["text"], src["id"])
            raw = Path(f"{prefix}-{voice_no:02d}.raw")
            entry = {
                "id": src["id"], "subset": src["subset"], "wav_ref": "",
                "sha256": "0" * 64, "bytes": 0, "samples": 0,
                "sample_rate": SAMPLE_RATE, "channels": 1, "format": "s16le",
                "duration_ms": 0, "synth_ms": round(ms, 1),
            }
            if m and int(m["rc"]) == 0 and int(m["eq"]) == 1 and raw.is_file():
                samples, wav_sha = raw_to_wav(raw, wav_path)
                entry.update({
                    "status": "ok",
                    "wav_ref": (f"<EVAL_ROOT>/ltvox/wav/{voice_id}"
                                + (f"/{lane}" if lane else "") + f"/{src['id']}.wav"),
                    "sha256": wav_sha,
                    "bytes": wav_path.stat().st_size,
                    "samples": samples,
                    "duration_ms": round(samples * 1000 / SAMPLE_RATE),
                    "rc": 0,
                })
                if samples != int(m["samples"]):
                    entry.update({"status": "failed", "error": "samples mismatch"})
                raw.unlink(missing_ok=True)
            else:
                entry.update({
                    "status": "failed",
                    "wav_ref": f"missing:{src['id']}",
                    "rc": int(m["rc"]) if m else -999,
                    "error": (proc.stderr.strip() or proc.stdout.strip() or "no result line")[-200:],
                })
            if entry["status"] != "ok":
                print(f"[{done}/{total}] {voice_id} {src['id']} FAILED: {entry.get('error')}",
                      file=sys.stderr)
            elif done % 20 == 0 or done == total:
                print(f"[{done}/{total}] {voice_id} {src['id']} "
                      f"samples={entry['samples']} wall_ms={entry['synth_ms']}")
            items.append(entry)

        ok = [it for it in items if it["status"] == "ok"]
        audio_s = sum(it["duration_ms"] for it in ok) / 1000.0
        synth_s = sum(it["synth_ms"] for it in ok) / 1000.0
        manifest = {
            "candidate": "ltvox",
            "corpus_sha256": corpus["corpus_sha256"],
            "generated_on": time.strftime("%Y-%m-%d"),
            "rtf_mode": "offline",
            "tool": {
                "name": "diis-ltvox-selfcheck (issue #60 accepted CLI seam)",
                "pin": LTVOX_PIN,
                "binary_sha256": binary_sha,
            },
            "weights": weights,
            "params": {
                "voice_id": voice_id, "voice_no": voice_no, "style": args.style,
                "lane": lane or "style1-primary",
                "sample_rate": SAMPLE_RATE, "channels": 1, "format": "s16le",
                "license": "Apache-2.0 (LtVox upstream, read-only reference)",
            },
            "items": items,
            "summary": {
                "total": len(items), "ok": len(ok),
                "failed": len(items) - len(ok),
                "audio_seconds": round(audio_s, 3),
                "synth_seconds": round(synth_s, 3),
                "mean_rtf": round(synth_s / audio_s, 5) if audio_s else None,
            },
            "notes": "per-sentence wall clock includes one engine init per process; "
                     "offline evaluation lane, not a TEST-TTS-* measurement.",
        }
        validate_manifest(manifest)
        manifest_path.write_text(
            json.dumps(manifest, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
        run_index["voices"][voice_id] = {
            "manifest": f"evidence/tts/raw/{manifest_path.name}",
            "summary": manifest["summary"],
        }
        print(f"voice {voice_id}: ok={len(ok)}/{len(items)} "
              f"audio={audio_s:.0f}s synth={synth_s:.0f}s mean_rtf={manifest['summary']['mean_rtf']}")

    batch_seconds = time.monotonic() - t_start
    run_index["wall_seconds"] = round(batch_seconds, 1)
    (out_repo / "ltvox-batch-run-index.json").write_text(
        json.dumps(run_index, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
        encoding="utf-8")
    print(f"batch done in {batch_seconds:.0f}s; manifests under {out_repo}")
    failed = sum(v["summary"]["failed"] for v in run_index["voices"].values())
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
