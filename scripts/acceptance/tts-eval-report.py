#!/usr/bin/env python3
"""P5-V11 (#66) assemble the auto-filled evaluation report skeleton.

Reads only committed evidence JSON under evidence/tts/ and writes
evidence/tts/P5-V11-EVAL-REPORT.md: every automated number is filled from the
run artifacts, while the manual blind-listening MOS and the OQ-12 selection
conclusion are left explicitly NOT RUN for #67 (P5-V12). This slice never
attaches numbers to TEST-TTS-001..007 verdicts (docs/21 §原则1 E3/E4 分道).
"""
import json
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
CORPUS = REPO_ROOT / "evidence/tts/corpus/tts-eval-corpus.json"
RAW = REPO_ROOT / "evidence/tts/raw"
OUT = REPO_ROOT / "evidence/tts/P5-V11-EVAL-REPORT.md"
CANDS = ("ltvox-01", "ltvox-02", "ltvox-03", "melotts")


def load(name: str, sub: Path = RAW):
    p = sub / name
    return json.loads(p.read_text(encoding="utf-8")) if p.is_file() else None


def cell(v, fmt="{:.4f}"):
    return fmt.format(v) if isinstance(v, (int, float)) else str(v)


def main() -> int:
    corpus = load("tts-eval-corpus.json", CORPUS.parent) or json.loads(
        CORPUS.read_text(encoding="utf-8"))
    src = load("melotts-source.json")
    oov = load("melotts-oov-check.json")
    cer_sum = load("cer-summary.json")
    bp = load("blind-pack-manifest.json")
    ln = load("loudnorm-stats.json")
    run_index = load("ltvox-batch-run-index.json")
    batches = {c: load(f"{c}-batch.json") for c in CANDS}

    L = []
    add = L.append
    add("# P5-V11 中文 TTS 音质与第二候选离线评估报告（自动化部分骨架）")
    add("")
    add("> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：" + time.strftime("%Y-%m-%d") +
        " ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)")
    add("")
    add("**目录**：[范围与声明](#范围与声明) · [评测文本集](#评测文本集) · "
        "[LtVox 自动跑批](#ltvox-自动跑批) · [MeloTTS 第二候选](#melotts-第二候选) · "
        "[参考 CER](#参考-cer) · [响度归一与盲听包](#响度归一与盲听包) · "
        "[盲听 MOS（留 #67）](#盲听-mos留-67) · [OQ-12 TTS 侧（留 #67）](#oq-12-tts-侧留-67) · "
        "[复现方式](#复现方式)")
    add("")
    add("## 范围与声明")
    add("")
    add("- 本报告覆盖工单 #66 的**纯自动化**部分：冻结评测文本集、LtVox 三声线离线跑批、"
        "MeloTTS 离线同集评估、参考 CER、响度归一与盲听包生成。人工盲听 MOS 与 OQ-12 "
        "选型结论留给 #67（P5-V12），本报告不预写结论。")
    add("- **非商业研究范围声明**（docs/21）：LtVox 权重训练语料含 AISHELL-3"
        "（CC BY-NC-ND 4.0），全项目限本机非商业研究（ADR-010 / RK-04），本报告不构成商用交付宣称。")
    add("- MeloTTS 第二候选为 MyShell.ai `vits-melo-tts-zh_en`（sherpa-onnx 官方预转换包），"
        "许可证 **MIT**（包内 LICENSE 保留于解压目录），来源 URL 见「MeloTTS 第二候选」节。")
    add("- 本切片全部为**离线评估口径**（`rtf_mode=offline`）：不产出 TEST-TTS-001..007 任何"
        "首包/流式判定数字；离线文件模式耗时只作 `offline_first_chunk_ms`/整段 RTF 参考，"
        "不与实时首包混称（docs/21 §合成参数矩阵）。")
    add("")
    add("## 评测文本集")
    add("")
    counts = corpus.get("counts", {}).get("per_subset", {})
    add(f"- 清单：`evidence/tts/corpus/tts-eval-corpus.json`（仅文本与元数据，不含音频）；"
        f"总数 **{corpus['counts']['total']}** 条，"
        + " / ".join(f"`{s}` {counts.get(s, 0)}" for s in ("base", "num", "mix", "proper")) + "。")
    add(f"- 清单 `corpus_sha256` = `{corpus['corpus_sha256']}`，全部候选批与 CER 报告引用同一哈希。")
    add("- 种子 `selection.seed = " + str(corpus['selection']['seed']) + "`；清洗规则：剔除 `#` 前缀注释行与 "
        "`{NICKNAME}` 类变量行、空白折叠；可复现性由 "
        "`scripts/acceptance/tts-eval-build-corpus.py --check` 与 `tests/python/test_tts_corpus.py` 断言"
        "（字节级再生成一致）。")
    add("- 文本全新自建，未复用 P4 ASR 测试源文本/RK-11 语料（单测含逐字与归一化交集去重断言）。")
    add("")
    add("## LtVox 自动跑批")
    add("")
    add("| 声线 | 条数(ok/总) | 音频时长(s) | 离线合成耗时(s) | 平均 RTF(offline) | 清单 |")
    add("|---|---|---|---|---|---|")
    for v in ("ltvox-01", "ltvox-02", "ltvox-03"):
        b = batches.get(v)
        if not b:
            add(f"| {v} | 缺清单 | | | | |")
            continue
        s = b["summary"]
        add(f"| {v}（style={b['params']['style']}） | {s['ok']}/{s['total']} "
            f"| {s['audio_seconds']:.1f} | {s['synth_seconds']:.1f} | {s['mean_rtf']} "
            f"| `evidence/tts/raw/{v}-batch.json` |")
    if run_index:
        add(f"\n- 跑批总墙钟 {run_index.get('wall_seconds', '?')} s（串行、无并发，docs/21 §运行隔离）；"
            "输出 WAV（16 kHz mono s16le）在持久盘 `<EVAL_ROOT>/ltvox/wav/<voice_id>/`，不入库。")
        add("- 权重固定：上游 pin `811d669b07eebcf96c9ad2b72fa022823eeef1c5`（只读、无训练/微调），"
            "各 blob SHA-256 记录于三份批清单 `weights[]`。")
        w0 = batches.get("ltvox-01", {}).get("weights", [])
        if w0:
            add("")
            add("| blob | 字节 | SHA-256(前16) | magic |")
            add("|---|---|---|---|")
            for w in w0:
                add(f"| `{w['name']}` | {w['bytes']} | `{w['sha256'][:16]}…` | `{w.get('magic','')}` |")
    add("- 合成接缝：`diis-ltvox-selfcheck`（#60/EV-TTS-001 已验收 CLI 面），每句一进程串行；"
        "`synth_ms` 为整句墙钟（含一次性引擎 init），属离线口径。")
    add("")
    add("## MeloTTS 第二候选")
    add("")
    if src:
        add(f"- 包：`vits-melo-tts-zh_en.tar.bz2`，来源 `{src['source_url']}`；"
            f"压缩包 SHA-256 `{src['archive_sha256']}`（{src['archive_bytes']} 字节，约 "
            f"{src['archive_bytes'] / 1024 / 1024:.1f} MiB）；`model.onnx` SHA-256 "
            f"`{src['files']['model.onnx']['sha256']}`（{src['files']['model.onnx']['bytes']} 字节）。")
        add(f"- 许可证：{src['license']['name']}（`{src['license']['header_line']}`），"
            "LICENSE 文件保留在解压目录（持久盘 `<XDG_DATA_HOME>/diis/models/tts/…`，不入 git）。")
        add(f"- 推理：{src['inference']['backend']}，"
            f"num_threads={src['inference']['num_threads']}；无需 espeak-ng-data；原生 "
            f"{src['native_sample_rate']} Hz。")
    if oov:
        add(f"- mix 子集 OOV 预检（定稿前）：检查 {oov['words_checked']} 词"
            f"（unique {oov['unique_words']}），`lexicon.txt`（SHA-256 "
            f"`{oov['lexicon_sha256'][:16]}…`，{oov['lexicon_entries']} 条目）内 OOV **{len(oov['oov'])}** 个；"
            "记录见 `evidence/tts/raw/melotts-oov-check.json`。"
            "LtVox 对词表外英文词按上游 `text8.h` 逐字母拼读，属已知行为。")
    b = batches.get("melotts")
    if b:
        s = b["summary"]
        add(f"- 离线同集合成：{s['ok']}/{s['total']} 条成功，音频 {s['audio_seconds']:.1f} s，"
            f"合成 {s['synth_seconds']:.1f} s，平均 RTF(offline)={s['mean_rtf']}"
            f"（sid=0、speed=1.0、num_threads={b['params']['num_threads']}，规则 FST 未启用——"
            "冻结清单无阿拉伯数字）；首包延迟列 `N/A (offline candidate)`。")
    add("- 仅评估用途：不接入实时链路、不参与 TEST-TTS-007（DEC-P5-006）。")
    add("")
    add("## 参考 CER")
    add("")
    if cer_sum:
        sc = cer_sum["common"]["scoring"]
        add(f"- 裁判链：P4 已验收 `diis-asr-service --engine sherpa`"
            f"（模型 `bilingual-zh-en-int8`，num_threads={cer_sum['common']['asr']['num_threads']}）"
            " + `diis-asr-harness --pace offline`；音频统一 16 kHz mono s16le"
            "（LtVox 原生直通、MeloTTS ffmpeg 重采样；归一化后盲听 WAV 不回喂 CER）。")
        add(f"- 归一化/计分复用 `scripts/acceptance/asr_normalize.py`"
            f"（`normalizer_sha256 = {sc['normalizer_sha256']}`）、`asr_metrics.py`"
            f"（`{sc['metrics_sha256'][:16]}…`），`(S+D+I)/N`，`digits=\"keep\"`。")
        add("")
        add("| 候选 | n | CER 均值 | 中位数 | p95 | 最大 | base | num | mix | proper |")
        add("|---|---|---|---|---|---|---|---|---|---|")
        for c in CANDS:
            if c not in cer_sum["candidates"]:
                continue
            e = cer_sum["candidates"][c]
            sub = e["cer_by_subset"]
            add(f"| {c} | {e['items']} | {e['cer']['mean']} | {e['cer']['median']} "
                f"| {e['cer']['p95']} | {e['cer']['max']} | "
                + " | ".join(cell(sub.get(s, {}).get("mean"), "{:.4f}")
                             for s in ("base", "num", "mix", "proper")) + " |")
        add("")
        add("> **声明（docs/21 §原则3）**：CER 受裁判 ASR 自身误差底噪与 TTS 发音偏移双重影响，"
            "仅作**同一清单（同一 corpus_sha256）、同一归一化、同一 ASR 裁判**下的候选间相对比较与"
            "整句崩坏/漏读筛查；不单独作为音质 PASS/FAIL 判据，不写入验收标准。数字口径为离线整段识别"
            "（rtf_mode=offline）。")
        for c in CANDS:
            f = load(f"cer-{c}.json")
            if not f:
                continue
            add("")
            add(f"### {c} 最差 5 条对照")
            add("")
            add("| id | 子集 | CER | 参考文本 | ASR 转写 |")
            add("|---|---|---|---|---|")
            for w in f["worst_5"]:
                ref = w["ref"].replace("|", "｜")
                hyp = (w["hyp"] or "（空）").replace("|", "｜")
                add(f"| {w['id']} | {w['subset']} | {w['cer']:.4f} | {ref} | {hyp} |")
    else:
        add("- （CER 数据未生成：`npm run eval:tts:cer`）")
    add("")
    add("## 响度归一与盲听包")
    add("")
    if bp:
        lc = bp["loudness"]
        add(f"- 归一目标：RMS **−20 dBFS**、峰值 **≤ −1 dBFS**；脚本 "
            f"`{lc['script']}`（SHA-256 `{lc['script_sha256']}`），策略见清单 notes。")
        lim = lc["per_candidate"]
        add("- 限幅记录：" + "，".join(
            f"{c}: soft-limit {v['softlimited']}/{v['total']}、低增益重归一 {v['relimited_lower_gain']}"
            for c, v in lim.items()) + "。")
        add(f"- 盲包：基准文本 {bp['baseline_texts']} 条（每子集 "
            + "／".join(str(v) for v in bp["per_subset"].values()) + "）× 4 候选 = "
            f"**{bp['samples']}** 条样本，随机盲序编码，位于持久盘 `{bp['pack_dir_masked']}`（不入库）；"
            f"映射表 `{bp['mapping_file_masked']}`（SHA-256 `{bp['mapping_sha256'][:16]}…`，"
            "评分结束后揭示）；答题表模板 `evidence/tts/blind-answer-sheet.md`。")
        add("- 采样率保留各候选原生值（LtVox 16 kHz、MeloTTS 44.1 kHz，docs/21 选项 A）；"
            "归一后 WAV 不用于 CER。")
        if ln:
            per = {c: [r for r in v if r["stage"] != "linear"]
                   for c, v in ln["per_candidate"].items()}
            add("- 非纯线性增益样本：" + "，".join(f"{c} {len(v)}" for c, v in per.items()) + "。")
    add("")
    add("## 盲听 MOS（留 #67）")
    add("")
    add("- NOT RUN：人工听评（含项目负责人本人）与 MOS 汇总属 #67；本包仅提供盲听素材、"
        "答题表与统计口径（主候选选定声线/style 可懂度 MOS ≥ 3.5 为可接受线，须披露各声线最低分与 "
        "≤2 分样本清单）。**AI 不编造人工评分。**")
    add("")
    add("## OQ-12 TTS 侧（留 #67）")
    add("")
    add("- NOT RUN：主 TTS 推荐结论（声线/style/场景）、是否引入第二实时 TTS 实现的建议，"
        "待人工盲听结果后由 #67 收口；本切片不预写选型结论。")
    add("- 已披露限制：`rate` 仅支持 1.0（DEC-P5-001 / REQ-TTS-001 语速偏差）；LtVox 声线固定 3 个。")
    add("")
    add("## 复现方式")
    add("")
    add("```bash")
    add("# 0) 目标机构建（LtVox 自检二进制 + P4 ASR 链）")
    add("LTVOX_UPSTREAM_DIR=<pinned checkout> npm run test:ltvox:target   # 构建+契约")
    add("cmake -S native -B build/native-sherpa -G Ninja -DDIIS_BUILD_MODEL_SERVICES=ON "
        "-DDIIS_BUILD_SHERPA_ASR=ON && cmake --build build/native-sherpa")
    add("# 1) 语料校验/再生（字节级）")
    add("npm run eval:tts:corpus")
    add("# 2) 跑批（串行；产物 WAV 只落持久盘 <EVAL_ROOT>，不入库）")
    add("npm run eval:tts:ltvox")
    add("npm run eval:tts:melotts:fetch   # 已批准下载：URL+SHA-256+MIT 校验")
    add("npm run eval:tts:melotts")
    add("# 3) 参考 CER（P4 已验收 ASR 链）与盲听包")
    add("npm run eval:tts:cer")
    add("npm run eval:tts:blindpack")
    add("# 4) 汇总报告与仓库内证据校验")
    add("npm run eval:tts:report")
    add("npm run eval:tts:verify")
    add("```")
    add("")
    add("- 证据文件（本报告引用，全部入库且不含音频/家目录字面量）：`evidence/tts/corpus/`、"
        "`evidence/tts/raw/*.json`、`evidence/tts/blind-answer-sheet.md`。")
    add("- 音频与权重：一律留持久盘且不入库（docs/21 §不入库与授权边界；`.gitignore` 已覆盖 *.wav/*.pcm）。")

    OUT.write_text("\n".join(L) + "\n", encoding="utf-8")
    print("wrote", OUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
