#!/usr/bin/env python3
"""P5-V11 (#66) loudness normalisation + blind-listening pack generator (docs/21 §盲听规程).

Pure-automation part only: it produces the balanced, blind-ordered pack and the
answer-sheet template; the human MOS scoring itself belongs to #67 (P5-V12).

  * baseline texts: seeded balanced sample of the frozen corpus, 8-10 per
    subset (32-40 total); one sample per candidate (ltvox-01..03 @ style=1
    primary run + melotts) per baseline text;
  * loudness: every WAV linearly gain-matched to RMS -20 dBFS; peak capped at
    -1 dBFS. If the linear gain would exceed the peak limit the sample gets a
    soft limiter and is counted; when more than 10% of a candidate's samples
    needed limiting, those samples are re-normalised with the gain lowered to
    fit the peak ceiling instead (docs/21 rule, recorded per stage);
  * original native sample rates are preserved (docs/21 option A, recorded);
  * blind: files get seeded random codes; the code->candidate/text mapping
    stays on the persistent disk (reveal only after scoring); the repo gets a
    mapping-free manifest + answer sheet template;
  * the normalised WAVs are NEVER fed back into CER (docs/21), CER uses the
    pre-normalisation 16 kHz copies produced by tts-eval-cer.py.

Usage: npm run eval:tts:blindpack -- [--per-subset 10]
"""
import argparse
import hashlib
import json
import math
import os
import random
import shutil
import struct
import sys
import time
import wave
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CORPUS = REPO_ROOT / "evidence/tts/corpus/tts-eval-corpus.json"
RAW_DIR = REPO_ROOT / "evidence/tts/raw"
CANDIDATES = ("ltvox-01", "ltvox-02", "ltvox-03", "melotts")
RMS_TARGET_DBFS = -20.0
PEAK_CEIL_DBFS = -1.0
FULL_SCALE = 32768.0
KNEE = 0.5  # soft-limiter start, as fraction of full scale


def dbfs(v: float) -> float:
    return 20.0 * math.log10(v) if v > 0 else float("-inf")


def amp(db: float) -> float:
    return 10.0 ** (db / 20.0)


CEIL = amp(PEAK_CEIL_DBFS)


def read_wav(path: Path) -> tuple:
    with wave.open(str(path), "rb") as w:
        assert w.getnchannels() == 1 and w.getsampwidth() == 2, f"expect mono s16le: {path}"
        frames = w.readframes(w.getnframes())
        rate = w.getframerate()
    n = len(frames) // 2
    samples = struct.unpack(f"<{n}h", frames[: n * 2])
    return samples, rate


def analyse(samples: list) -> tuple:
    peak = max(max(samples), -min(samples)) / FULL_SCALE if samples else 0.0
    rms = math.sqrt(sum(s * s for s in samples) / len(samples)) / FULL_SCALE if samples else 0.0
    return peak, rms


def soft_limit(y: list) -> tuple:
    """Compress above KNEE into (KNEE, CEIL) via tanh; returns (out, hit_count)."""
    out = []
    hits = 0
    span = CEIL - KNEE
    for v in y:
        a = abs(v)
        if a <= KNEE:
            out.append(v)
            continue
        hits += 1
        out.append(math.copysign(KNEE + span * math.tanh((a - KNEE) / span), v))
    return out, hits


def normalise(samples: list, rate: int) -> tuple:
    """Return dict with final samples + loudness stage record (docs/21 policy)."""
    peak, rms = analyse(samples)
    rec = {"peak_before_dbfs": round(dbfs(peak), 2), "rms_before_dbfs": round(dbfs(rms), 2),
           "stage": "linear", "clipped_samples": 0, "gain_db": None}
    if rms == 0.0:
        rec.update({"stage": "silent", "gain_db": 0.0})
        return samples, rec
    g_target = amp(RMS_TARGET_DBFS - dbfs(rms))
    g_max = (CEIL / peak) if peak > 0 else float("inf")
    if g_target <= g_max:
        out = [min(max(v * g_target, -CEIL), CEIL) for v in
               (s / FULL_SCALE for s in samples)]
        rec["gain_db"] = round(20.0 * math.log10(g_target), 2)
        clipped = [v for v in out if abs(v) > CEIL]
        if clipped:  # rounding guard, should not happen
            out, hits = soft_limit(out)
            rec["clipped_samples"] = hits
            rec["stage"] = "softlimit"
        return out, rec
    # linear gain would clip: soft-limit first (stage recorded; a later
    # re-run with lowered gain happens if the candidate exceeds 10% limited)
    y = [v * g_target for v in (s / FULL_SCALE for s in samples)]
    out, hits = soft_limit(y)
    rec.update({"stage": "softlimit", "clipped_samples": hits,
                "gain_db": round(20.0 * math.log10(g_target), 2)})
    return out, rec


def relimit_lower_gain(samples: list, rec: dict) -> tuple:
    """docs/21 fallback: lower the gain to fit the peak ceiling (no soft clip)."""
    peak, rms = analyse(samples)
    g = min(amp(RMS_TARGET_DBFS - dbfs(rms)), (CEIL / peak) if peak else 1.0)
    out = [v * g for v in (s / FULL_SCALE for s in samples)]
    rec.update({"stage": "lowered-gain", "clipped_samples": 0,
                "gain_db": round(20.0 * math.log10(g), 2)})
    return out, rec


def write_wav(path: Path, samples_float: list, rate: int) -> tuple:
    ints = [int(max(-32768.0, min(32767.0, round(v * 32767.0)))) for v in samples_float]
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(struct.pack(f"<{len(ints)}h", *ints))
    peak, rms = analyse(ints)
    return {"peak_after_dbfs": round(dbfs(peak), 2), "rms_after_dbfs": round(dbfs(rms), 2),
            "sha256": hashlib.sha256(path.read_bytes()).hexdigest()}


def blind_code(rng: random.Random) -> str:
    alphabet = "abcdefghjkmnpqrstuvwxyz23456789"
    while True:
        code = "".join(rng.choice(alphabet) for _ in range(6))
        yield_code = code
        if len(yield_code) == 6:
            return yield_code


def main(argv) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--per-subset", type=int, default=10, help="8..10 per docs/21")
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--eval-root", default=None)
    args = ap.parse_args(argv)
    if not 8 <= args.per_subset <= 10:
        raise SystemExit("per-subset must be 8..10 (docs/21)")

    corpus = json.loads(CORPUS.read_text(encoding="utf-8"))
    root = Path(args.eval_root or os.environ.get(
        "DIIS_TTS_EVAL_ROOT",
        str(Path(os.environ.get("XDG_DATA_HOME", str(Path.home() / ".local/share")))
            / "diis" / "eval" / "tts-p5-v11"))).expanduser().resolve()
    seed = corpus["selection"]["seed"]
    rng = random.Random(f"{seed}-blindpack")

    by_subset = {}
    for it in corpus["items"]:
        by_subset.setdefault(it["subset"], []).append(it)
    baseline = []
    for s in ("base", "num", "mix", "proper"):
        picked = rng.sample(by_subset[s], args.per_subset)
        baseline.extend(sorted(picked, key=lambda x: x["id"]))
    if args.limit:
        baseline = baseline[: args.limit]

    src_dirs = {c: (root / "ltvox" / "wav" / c) for c in CANDIDATES if c.startswith("ltvox")}
    src_dirs["melotts"] = root / "melotts" / "wav"
    norm_dir = root / "blind" / "normalized"
    pack_dir = root / "blind" / "pack"
    pack_dir.mkdir(parents=True, exist_ok=True)

    per_candidate_records = {c: [] for c in CANDIDATES}
    mapping = {}
    used_codes = set()
    texts = {it["id"]: it["text"] for it in corpus["items"]}
    for it in baseline:
        for cand in CANDIDATES:
            src = src_dirs[cand] / f"{it['id']}.wav"
            if not src.is_file():
                raise SystemExit(f"missing source wav for loudnorm: {src}")
            samples, rate = read_wav(src)
            out, rec = normalise(samples, rate)
            per_candidate_records[cand].append(rec)
            rec["item_id"] = it["id"]
            rec["subset"] = it["subset"]
            rec["candidate"] = cand
            rec["rate"] = rate
            norm_path = norm_dir / cand / f"{it['id']}.wav"
            stats = write_wav(norm_path, out, rate)
            rec.update(stats)
            code = blind_code(rng)
            while code in used_codes:
                code = blind_code(rng)
            used_codes.add(code)
            dst = pack_dir / f"{code}.wav"
            shutil.copyfile(norm_path, dst)
            mapping[code] = {
                "candidate": cand, "item_id": it["id"], "subset": it["subset"],
                "text": texts[it["id"]],
                "normalized_wav_masked": f"<EVAL_ROOT>/blind/normalized/{cand}/{it['id']}.wav",
                "pack_wav_masked": f"<EVAL_ROOT>/blind/pack/{code}.wav",
                "wav_sha256": stats["sha256"],
            }

    # docs/21: >10% soft-limited per candidate -> re-normalise those with lowered gain
    relimit_report = {}
    for cand, recs in per_candidate_records.items():
        limited = [r for r in recs if r["stage"] == "softlimit"]
        relimit_report[cand] = {"total": len(recs), "softlimited": len(limited),
                                "relimited_lower_gain": 0}
        if limited and len(limited) / len(recs) > 0.10:
            for r in limited:
                it_id = r["item_id"]
                src = src_dirs[cand] / f"{it_id}.wav"
                samples, rate = read_wav(src)
                out, new_rec = relimit_lower_gain(samples, dict(r))
                stats = write_wav(norm_dir / cand / f"{it_id}.wav", out, rate)
                r.update(new_rec)
                r.update(stats)
                # refresh pack + mapping
                code = next(c for c, m in mapping.items()
                            if m["candidate"] == cand and m["item_id"] == it_id)
                shutil.copyfile(norm_dir / cand / f"{it_id}.wav", pack_dir / f"{code}.wav")
                mapping[code]["wav_sha256"] = stats["sha256"]
                relimit_report[cand]["relimited_lower_gain"] += 1

    blind_dir = root / "blind"
    mapping_path = blind_dir / "mapping.json"
    mapping_blob = json.dumps(mapping, ensure_ascii=False, indent=2, sort_keys=True) + "\n"
    mapping_path.write_text(mapping_blob, encoding="utf-8")

    manifest = {
        "generated_on": time.strftime("%Y-%m-%d"),
        "corpus_sha256": corpus["corpus_sha256"],
        "seed": seed,
        "selection": "seeded rng.sample per subset (order: subset, item id); candidates "
                     "ltvox-01..03 (style=1 primary batch) + melotts offline",
        "baseline_texts": len(baseline),
        "per_subset": {s: sum(1 for i in baseline if i["subset"] == s)
                       for s in ("base", "num", "mix", "proper")},
        "samples": len(mapping),
        "candidates": list(CANDIDATES),
        "loudness": {
            "target_rms_dbfs": RMS_TARGET_DBFS, "peak_ceiling_dbfs": PEAK_CEIL_DBFS,
            "policy": "linear gain to RMS target; soft limiter (tanh knee 0.5 FS) when the "
                      "linear gain would exceed the peak ceiling; if >10% of a candidate's "
                      "samples are limited, re-normalise those with lowered gain (docs/21)",
            "sample_rate_policy": "native rates preserved (LtVox 16k, MeloTTS 44.1k); "
                                  "report notes docs/21 option A",
            "script": "scripts/acceptance/tts-eval-loudnorm-blindpack.py",
            "script_sha256": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
            "per_candidate": {c: {"softlimited": v["softlimited"],
                                   "relimited_lower_gain": v["relimited_lower_gain"],
                                   "total": v["total"]}
                              for c, v in relimit_report.items()},
        },
        "pack_dir_masked": "<EVAL_ROOT>/blind/pack/",
        "mapping_file_masked": "<EVAL_ROOT>/blind/mapping.json",
        "mapping_sha256": hashlib.sha256(mapping_blob.encode("utf-8")).hexdigest(),
        "blind_codes_sorted_sha256": hashlib.sha256(
            "\n".join(sorted(mapping)).encode("utf-8")).hexdigest(),
        "codes": sorted(mapping),
        "disclosure": "mapping stays on persistent disk; reveal after all raters finish "
                      "(manual scoring is #67 / P5-V12).",
    }
    (RAW_DIR / "blind-pack-manifest.json").write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
        encoding="utf-8")
    (RAW_DIR / "loudnorm-stats.json").write_text(json.dumps(
        {"corpus_sha256": corpus["corpus_sha256"],
         "per_candidate": {c: recs for c, recs in per_candidate_records.items()}},
        ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    write_answer_sheet(REPO_ROOT / "evidence/tts/blind-answer-sheet.md", manifest)
    print(f"blind pack: {len(baseline)} baseline texts x {len(CANDIDATES)} candidates = "
          f"{len(mapping)} samples under <EVAL_ROOT>/blind/pack/")
    for c, v in relimit_report.items():
        print(f"  {c}: softlimited {v['softlimited']}/{v['total']}, "
              f"relimited-lower-gain {v['relimited_lower_gain']}")
    return 0


def write_answer_sheet(path: Path, manifest: dict) -> None:
    codes = manifest["codes"]
    lines = [
        "# P5-V11 盲听答题表（可懂度评分模板，人工评分环节属 #67）",
        "",
        "> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：" + manifest["generated_on"] +
        " ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)",
        "",
        "**目录**：[说明](#说明) · [评分规则](#评分规则) · [答题表](#答题表) · [汇总区](#汇总区)",
        "",
        "## 说明",
        "",
        f"- 盲包由 `scripts/acceptance/tts-eval-loudnorm-blindpack.py` 自动生成"
        f"（清单 sha256 `evidence/tts/raw/blind-pack-manifest.json`，样本 {manifest['samples']} 条，"
        f"基准文本 {manifest['baseline_texts']} 条 × 候选 4 个：LtVox ltvox-01/02/03（style=1 主测批）"
        "与 MeloTTS 离线批）。",
        "- 所有样本已按 docs/21 响度归一（RMS −20 dBFS、峰值 ≤ −1 dBFS；限幅记录见清单 JSON），"
        "采样率保留各候选原生值，用支持无损 WAV 的播放器收听。",
        "- 盲序文件位于评测持久盘 `<EVAL_ROOT>/blind/pack/`（不入库）；候选↔文件映射表评分结束前不揭示。",
        "- 本表只做「清晰可懂度」主评分（1–5 整数）；「自然度」为观察项，不设通过线。",
        "",
        "## 评分规则",
        "",
        "- 1 = 完全听不懂 … 5 = 完全清晰自然易懂（docs/21 §评分方式）。",
        "- 每条至少完整播放一遍再打分；不确定可重听，但最终只填一个整数。",
        "- 主候选可懂度 MOS ≥ 3.5 为音质可接受线；披露各声线最低分与 ≤2 分样本清单，严禁隐藏低分。",
        "",
        "## 答题表",
        "",
        "| # | 盲听样本编码 | 可懂度(1-5) | 自然度(观察) | 备注 |",
        "|---|---|---|---|---|",
    ]
    for i, code in enumerate(codes, start=1):
        lines.append(f"| {i} | `{code}.wav` |  |  |  |")
    lines += [
        "",
        "## 汇总区",
        "",
        "- 听评人：＿＿＿＿　日期：＿＿＿＿",
        "- 各声线/候选 MOS、最低分、≤2 分样本清单与根因：由 #67 汇总回填本仓（本报告骨架仅留位）。",
        "- 评分完成后按清单 `mapping_sha256` 核对映射表再揭示（映射在持久盘 `<EVAL_ROOT>/blind/mapping.json`）。",
        "",
    ]
    path.write_text("\n".join(lines), encoding="utf-8")


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
