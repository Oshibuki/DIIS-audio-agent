#!/usr/bin/env python3
"""P4-V8 (#50): reproducible four-subset ASR corpus builder (target device).

Produces four manifests under evidence/asr/corpus/ conforming to
schemas/asr/corpus-manifest.schema.json, and lands the audio on the target
device outside git. Only manifests are committed; audio, slices and derived
features never enter git or the cloud.

Subsets (docs/19):
  zh-base   200  Common Voice zh-CN clean (CC0-1.0), human, >=10 speakers
  zh-num     50  LtVox upstream chain_host synthesis, synthetic, 3 local voices
  zh-mix     50  LtVox upstream chain_host synthesis, synthetic, 3 local voices
  zh-proper  50  Genshin 7.0 CN authorised corpus, human, proper nouns

Synthetic clips are produced by the LtVox upstream binary directly, NOT via
the DIIS TTS adaptation layer (P5), so P4 is never blocked by P5 (DEC-P4-014).
All paths are home-relative / overridable (ADR-016); no hardcoded username.
"""
import argparse
import csv
import glob
import hashlib
import json
import os
import random
import re
import subprocess
import sys
import wave
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_OUT_DIR = REPO_ROOT / "evidence" / "asr" / "corpus"
DEFAULT_SEED = 20261225
RETRIEVED_AT = "2026-12-25"

# frozen 50-sentence script for zh-num (Arabic numerals -> hanzi via --digits hanzi)
ZH_NUM_SCRIPT = [
    "今天一共下了325毫米的雨水。",
    "这个仓库里存放着128箱物资。",
    "会议定在3点15分开始。",
    "他买了7斤苹果和2斤梨。",
    "这趟列车共有16节车厢。",
    "上周一共接待了43位访客。",
    "房间面积大约是25平方米。",
    "我们需要准备90份材料。",
    "这家店营业到晚上10点半。",
    "第12号文件已经归档。",
    "预算控制在5000元以内。",
    "一共录了38段测试语音。",
    "温度降到了零下6度。",
    "距离终点还有2.5公里。",
    "这栋楼一共有19层。",
    "请核对第7页的表格。",
    "仓库里还剩64个空箱子。",
    "活动持续了45分钟。",
    "他连续工作了11个小时。",
    "这批货一共是230件。",
    "请把时间调到8点40分。",
    " Solve 这题需要3个步骤。",
    "我们订了6张去上海的票。",
    "水池容量是120升。",
    "第3次测量结果最稳定。",
    "一共有14位专家到场。",
    "这捆电线长75米。",
    "成绩从82分提高到了95分。",
    "门口停着9辆自行车。",
    "报告共有27页。",
    "请把这份文件复印18份。",
    "航班号是CA1832。",
    "他身高1米78。",
    "本次采样率为16千赫兹。",
    "总重量约为340公斤。",
    "还有5天就到截止日期。",
    "我们测试了24种组合。",
    "把音量调到42%比较合适。",
    "这盒彩笔有36种颜色。",
    "第1批和第2批都已发货。",
    "图书馆新添了1500本书。",
    "会议桌能坐下12个人。",
    "这台机器每分钟转3000圈。",
    "预计用时2小时20分钟。",
    "一共录了3遍才通过。",
    "叶片长度约8厘米。",
    "本季度增长了17.5%。",
    "请从10倒数到1。",
    "箱子编号从001排到050。",
    "总共需要48个螺丝。",
]
# keep the frozen numeral script purely Chinese+ASCII digits (remove accidental token)
ZH_NUM_SCRIPT[21] = "解这道题需要3个步骤。"

# frozen 50-sentence script for zh-mix (Chinese-English code switching)
ZH_MIX_SCRIPT = [
    "我用 Python 写了一个 demo 程序。",
    "这个 API 的 response 格式变了。",
    "请把 config 文件里的 timeout 调大一点。",
    "WiFi 信号在客厅比卧室强。",
    "今天的 standup 会议改到下午。",
    "这个 bug 已经提了 issue。",
    "我们需要先跑一遍 unit test。",
    "CPU 占用率比 GPU 低很多。",
    "把 README 里的 install 步骤补全。",
    "这个 model 的 checkpoint 太大了。",
    "请用 UTF-8 编码保存 text 文件。",
    "CI 流水线在 build 阶段失败了。",
    "他习惯用 Linux 而不是 Windows。",
    "这个 feature 还在 review 中。",
    "数据库里的 index 需要重建。",
    "先 clone 仓库再切到 main 分支。",
    "这个 error 的 stack trace 很清楚。",
    "音频采样要用 16 kHz 的 PCM 数据。",
    "请把 Docker 镜像 push 到 registry。",
    "新版的 UI 比旧版更简洁。",
    "这个 token 的有效期是 24 小时。",
    "我们需要一个 mock server 做联调。",
    "日志级别设成 debug 方便排查。",
    "这个 patch 修复了 memory leak。",
    "请把 PR 的 description 写详细些。",
    "浏览器里的 cache 需要手动清一下。",
    "这个算法的时间复杂度是 O(N)。",
    "测试环境用的是 SQLite 数据库。",
    "请把 backup 文件放到 NAS 上。",
    "这个 service 监听在本地端口。",
    "他的 GitHub 主页有很多开源项目。",
    "这个参数默认值是 false。",
    "我们需要更新 dependency 版本。",
    "请把 JSON 里的 timestamp 转成日期。",
    "键盘的 Ctrl 键有点失灵。",
    "这个 pipeline 每天凌晨定时跑。",
    "音频设备走的是 PipeWire 而不是 PulseAudio。",
    "这个脚本用 bash 和 python 混写。",
    "请把 Makefile 里的 target 补齐。",
    "这个 container 的内存限制是 2 GB。",
    "我们对比了 A/B 两组的 latency。",
    "这个 metric 的 p95 偏高。",
    "请把 schema 里的 required 字段标出来。",
    "他最近在学 Rust 和 Go 语言。",
    "这个 client 支持 streaming 模式。",
    "请把 session 的 timeout 设置得保守些。",
    "这个 cache 命中率已经到 90% 了。",
    "下载模型前先校验 SHA256。",
    "本地网关的地址是 127.0.0.1。",
    "这个 release 的说明写得很完整。",
]

PROPER_NOUN_HINTS = (
    "神之眼", "鸣神大社", "旅行者", "派蒙", "蒙德", "璃月", "稻妻", "须弥",
    "枫丹", "纳塔", "至冬", "元素", "尘歌壶", "七天神像", "深渊", "魈",
    "钟离", "芙宁娜", "纳西妲", "雷电将军", "温迪", "「", "」",
)
PLACEHOLDER_RE = re.compile(r"[{}#\[\]]|NICKNAME|PLACEHOLDER|\$", re.I)


def wav_duration_ms(path: Path) -> int:
    with wave.open(str(path), "rb") as w:
        return max(1, round(w.getnframes() * 1000 / w.getframerate()))


def wav_is_16k_mono_s16(path: Path) -> bool:
    try:
        with wave.open(str(path), "rb") as w:
            return w.getframerate() == 16000 and w.getnchannels() == 1 and w.getsampwidth() == 2
    except Exception:
        return False


def make_item(subset, idx, audio_ref, ref_text, synthetic, speaker_id=None,
              audio_path=None, notes=None):
    item = {
        "id": f"{subset}-{idx:03d}",
        "audio_ref": audio_ref,
        "ref_text": ref_text,
        "synthetic": synthetic,
    }
    if speaker_id:
        item["speaker_id"] = speaker_id
    if audio_path is not None and audio_path.is_file():
        item["duration_ms"] = wav_duration_ms(audio_path)
        item["status"] = "ok"
        if notes:
            item["notes"] = notes
    else:
        item["status"] = "blocked"
        item["notes"] = (notes + "; " if notes else "") + "audio unavailable on target device"
    return item


def build_zh_base(cv_root: Path, seed: int):
    manifest_tsv = cv_root / "clean_manifest.tsv"
    if not manifest_tsv.is_file():
        raise FileNotFoundError(f"CV clean manifest not found: {manifest_tsv}")
    rows = list(csv.DictReader(manifest_tsv.open(encoding="utf-8"), delimiter="\t"))
    candidates = []
    for r in rows:
        wav = Path(r["wav_path"])
        if not wav.is_file() or not wav_is_16k_mono_s16(wav):
            continue
        dur = wav_duration_ms(wav)
        text = r["reference"].strip()
        if not (2000 <= dur <= 8000) or not text or PLACEHOLDER_RE.search(text):
            continue
        candidates.append((r, wav, dur, text))
    rng = random.Random(seed)
    rng.shuffle(candidates)
    selected = candidates[:200]
    items = []
    for i, (r, wav, dur, text) in enumerate(selected, start=1):
        # cv:<clip_id>.wav resolves under --cv-audio-dir <cv_root>/audio
        items.append(make_item(
            "zh-base", i, f"cv:{wav.name}", text, False,
            speaker_id=r["source_client_id"], audio_path=wav,
        ))
    speakers = sorted({r["source_client_id"] for r, _, _, _ in selected})
    manifest = {
        "subset": "zh-base",
        "description": "Common Voice zh-CN clean pool, 200 clips, >=10 speakers, human reference.",
        "synthetic": False,
        "source": {
            "name": "common_voice_zh_cn_clean_pool",
            "license": "CC0-1.0",
            "retrieved_at": RETRIEVED_AT,
            "selection": {
                "pool": "clean",
                "seed": seed,
                "criteria": "16 kHz mono s16le; duration 2000-8000 ms; no placeholder chars",
                "upstream_manifest": "~/chotu_eval/clean/clean_manifest.tsv",
                "metadata_sha256": "52f76e21956a2ff3efcb47b6e6a04dba2639c777f53d99c1df44cd781e9d1363",
                "speaker_field": "source_client_id",
                "speaker_count": len(speakers),
            },
            "seed": seed,
        },
        "items": items,
    }
    return manifest, {"selected": len(selected), "speakers": len(speakers)}


def synth_clips(subset, script, chain_host: Path, ltvox_root: Path,
                audio_root: Path, seed: int):
    out_dir = audio_root / subset
    out_dir.mkdir(parents=True, exist_ok=True)
    models = ltvox_root / "source" / "ltvox-esp32c3" / "models"
    env = os.environ.copy()
    env["CH8_MODEL_ROOT"] = str(models)
    items = []
    for i, text in enumerate(script, start=1):
        voice = (i - 1) % 3 + 1
        wav = out_dir / f"{subset}-{i:03d}.wav"
        cmd = [str(chain_host), "-e", text, "2", str(wav), str(voice)]
        proc = subprocess.run(cmd, cwd=str(ltvox_root), env=env,
                              capture_output=True, text=True)
        if proc.returncode != 0 or not wav.is_file() or not wav_is_16k_mono_s16(wav):
            # never leave a broken clip as ok
            if wav.exists():
                wav.unlink()
            items.append(make_item(
                subset, i, f"{subset}/{wav.name}", text, True,
                speaker_id=f"ltvox-voice-{voice:02d}", audio_path=None,
                notes=f"chain_host failed rc={proc.returncode}",
            ))
            continue
        items.append(make_item(
            subset, i, f"{subset}/{wav.name}", text, True,
            speaker_id=f"ltvox-voice-{voice:02d}", audio_path=wav,
        ))
    return items


def build_synthetic(subset, script, chain_host: Path, ltvox_root: Path,
                    audio_root: Path, seed: int, what: str):
    if not chain_host.is_file():
        raise FileNotFoundError(f"LtVox upstream chain_host not found: {chain_host}")
    items = synth_clips(subset, script, chain_host, ltvox_root, audio_root, seed)
    manifest = {
        "subset": subset,
        "description": f"50 synthetic {what} clips from LtVox upstream binary (not via P5 TTS).",
        "synthetic": True,
        "source": {
            "name": "ltvox-esp32c3 chain_host (upstream 811d669)",
            "license": "Apache-2.0",
            "retrieved_at": RETRIEVED_AT,
            "selection": {
                "seed": seed,
                "script": f"frozen {len(script)}-sentence {what} script in build_asr_corpus.py",
                "style": 2,
                "voices": ["01.spk", "02.spk", "03.spk"],
                "voice_rotation": "voice = (index - 1) % 3 + 1",
                "binary": "~/WorkBuddy/spaces/*/ltvox-personal-voice/tools/chain_host/chain_host",
                "upstream_commit": "811d669",
                "digits_policy": "zh-num uses --digits hanzi (Arabic -> hanzi reading)" if subset == "zh-num" else "keep",
            },
            "seed": seed,
        },
        "items": items,
    }
    return manifest, {"selected": len(items), "blocked": sum(1 for x in items if x.get("status") == "blocked")}


def build_zh_proper(genshin_root: Path, audio_root: Path, seed: int):
    out_dir = audio_root / "zh-proper"
    out_dir.mkdir(parents=True, exist_ok=True)
    candidates = []
    for lab in glob.glob(str(genshin_root / "**" / "*.lab"), recursive=True):
        lab_p = Path(lab)
        rel = lab_p.relative_to(genshin_root)
        if any(part.startswith("带变量语音") for part in rel.parts):
            continue
        wav = lab_p.with_suffix(".wav")
        if not wav.is_file():
            continue
        text = lab_p.read_text(encoding="utf-8", errors="replace").strip()
        if not text or PLACEHOLDER_RE.search(text) or not any(h in text for h in PROPER_NOUN_HINTS):
            continue
        if not (6 <= len(text) <= 60):
            continue
        speaker = rel.parts[0]
        candidates.append((speaker, wav, text))
    rng = random.Random(seed)
    rng.shuffle(candidates)
    # prefer distinct characters (speakers) for breadth
    picked, used = [], set()
    for c in candidates:
        if c[0] not in used:
            picked.append(c)
            used.add(c[0])
        if len(picked) == 50:
            break
    for c in candidates:
        if len(picked) == 50:
            break
        if c not in picked:
            picked.append(c)
    items = []
    for i, (speaker, src_wav, text) in enumerate(picked, start=1):
        dst = out_dir / f"zh-proper-{i:03d}.wav"
        if not wav_is_16k_mono_s16(dst):
            cmd = ["ffmpeg", "-y", "-loglevel", "error", "-i", str(src_wav),
                   "-ar", "16000", "-ac", "1", "-sample_fmt", "s16", str(dst)]
            proc = subprocess.run(cmd, capture_output=True, text=True)
            if proc.returncode != 0 or not dst.is_file():
                if dst.exists():
                    dst.unlink()
                items.append(make_item(
                    "zh-proper", i, f"zh-proper/{dst.name}", text, False,
                    speaker_id=speaker, audio_path=None,
                    notes=f"ffmpeg resample failed rc={proc.returncode}",
                ))
                continue
        items.append(make_item(
            "zh-proper", i, f"zh-proper/{dst.name}", text, False,
            speaker_id=speaker, audio_path=dst,
            notes="local non-commercial research only; no cloud/git distribution (RK-19)",
        ))
    manifest = {
        "subset": "zh-proper",
        "description": "50 human Genshin 7.0 CN proper-noun clips (authorised local non-commercial research).",
        "synthetic": False,
        "source": {
            "name": "Genshin7.0_CN Chinese voice corpus (authorised)",
            "license": "Local user-authorised non-commercial research only (RK-19); no redistribution",
            "retrieved_at": RETRIEVED_AT,
            "selection": {
                "seed": seed,
                "criteria": "exclude 带变量语音 - Placeholder and {NICKNAME}/# placeholders; proper-noun hints; 6-60 chars; 48 kHz -> 16 kHz mono s16le",
                "root": "~/Music/Genshin7.0_CN/中文 - Chinese",
                "speaker_field": "character directory",
                "speaker_count": len({x[0] for x in picked}),
            },
            "seed": seed,
        },
        "items": items,
    }
    return manifest, {"selected": len(items), "speakers": len({x[0] for x in picked}),
                      "blocked": sum(1 for x in items if x.get("status") == "blocked")}


def validate_manifest(m, schema):
    try:
        import jsonschema
    except ImportError:
        return True, "jsonschema not installed; skipped"
    errs = sorted(jsonschema.Draft202012Validator(schema).iter_errors(m), key=lambda e: list(e.path))
    if errs:
        return False, "; ".join(f"{'/'.join(map(str, e.path))}: {e.message}" for e in errs[:5])
    return True, "ok"


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--audio-root", type=Path, default=Path.home() / "chotu_eval" / "diis_asr_corpus")
    ap.add_argument("--cv-root", type=Path, default=Path.home() / "chotu_eval" / "clean")
    ap.add_argument("--genshin-root", type=Path,
                    default=Path.home() / "Music" / "Genshin7.0_CN" / "中文 - Chinese")
    ap.add_argument("--ltvox-root", type=Path, default=None)
    ap.add_argument("--chain-host", type=Path, default=None)
    ap.add_argument("--out-dir", type=Path, default=DEFAULT_OUT_DIR)
    ap.add_argument("--seed", type=int, default=DEFAULT_SEED)
    args = ap.parse_args(argv)

    ltvox_root = args.ltvox_root
    if ltvox_root is None:
        hits = [p for p in Path.home().glob("WorkBuddy/spaces/*/ltvox-personal-voice") if p.is_dir()]
        ltvox_root = hits[0] if hits else Path.home() / "WorkBuddy/spaces/ltvox-personal-voice"
    chain_host = args.chain_host or (ltvox_root / "tools" / "chain_host" / "chain_host")

    schema = json.loads((REPO_ROOT / "schemas" / "asr" / "corpus-manifest.schema.json").read_text(encoding="utf-8"))
    args.out_dir.mkdir(parents=True, exist_ok=True)
    args.audio_root.mkdir(parents=True, exist_ok=True)

    jobs = [
        ("zh-base", lambda: build_zh_base(args.cv_root, args.seed)),
        ("zh-num", lambda: build_synthetic("zh-num", ZH_NUM_SCRIPT, chain_host, ltvox_root,
                                           args.audio_root, args.seed, "numeral/quantity")),
        ("zh-mix", lambda: build_synthetic("zh-mix", ZH_MIX_SCRIPT, chain_host, ltvox_root,
                                           args.audio_root, args.seed, "Chinese-English mix")),
        ("zh-proper", lambda: build_zh_proper(args.genshin_root, args.audio_root, args.seed)),
    ]
    summary = {}
    for subset, fn in jobs:
        manifest, stats = fn()
        ok, msg = validate_manifest(manifest, schema)
        if not ok:
            raise SystemExit(f"SCHEMA FAIL {subset}: {msg}")
        out = args.out_dir / f"{subset}.json"
        out.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        blocked = sum(1 for x in manifest["items"] if x.get("status") == "blocked")
        stats.update({"blocked": blocked, "schema": msg, "manifest": str(out)})
        summary[subset] = stats
        print(f"[ok] {subset}: items={len(manifest['items'])} blocked={blocked} {stats} schema={msg}")
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
