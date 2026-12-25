# ASR 四子集语料清单（P4-V8 / #50）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../../docs/00-DOCUMENT-INDEX.md)

**目录**：[构成](#构成) · [复现](#复现) · [音频引用与落盘](#音频引用与落盘) · [许可证与授权边界](#许可证与授权边界)

## 构成

四份清单均通过 `schemas/asr/corpus-manifest.schema.json` 校验，随机种子 `20261225`，仅清单入库。

| 清单 | 条数 | 标注 | 说话人 | 来源 | 许可证 |
|---|---|---|---|---|---|
| [zh-base.json](zh-base.json) | 200 | `human` | 165（CV `source_client_id`） | Common Voice zh-CN clean 池 | CC0-1.0 |
| [zh-num.json](zh-num.json) | 50 | `synthetic` | 3（LtVox `01/02/03.spk`） | LtVox 上游 `chain_host` 811d669 | Apache-2.0（权重限非商业研究） |
| [zh-mix.json](zh-mix.json) | 50 | `synthetic` | 3（LtVox `01/02/03.spk`） | LtVox 上游 `chain_host` 811d669 | Apache-2.0（权重限非商业研究） |
| [zh-proper.json](zh-proper.json) | 50 | `human` | 50（角色目录） | 已授权 Genshin 7.0 CN 中文语料 | 仅本机非商业研究评测（RK-19） |

- `zh-base`：16 kHz mono s16le、时长 2000–8000 ms、无占位符；`source_client_id` 统计来自 CV 元数据（`metadata_sha256=52f76e21956a2ff3efcb47b6e6a04dba2639c777f53d99c1df44cd781e9d1363`）。
- `zh-num` / `zh-mix`：固定 50 句数字/数量表达与中英混读脚本，`chain_host -e TEXT 2 OUT.wav VOICE`，音色按 `(index-1)%3+1` 轮换；`zh-num` 用 `digits="hanzi"` 归一化。合成语料由上游二进制直接产出，不经 P5 TTS 适配层（DEC-P4-014）。
- `zh-proper`：剔除 `带变量语音 - Placeholder` 目录与含 `{NICKNAME}`/`#` 等占位符的文本，48 kHz 经 ffmpeg 转 16 kHz mono s16le。
- 四份清单当前 `status=ok` 共 350 条、`blocked=0`；目标机解析失败时按 Schema 标 `status=blocked` 并计数。

## 复现

```bash
.venv/bin/python scripts/acceptance/build_asr_corpus.py
```

脚本默认把音频落盘到 `~/chotu_eval/diis_asr_corpus/`（可用 `--audio-root` 覆盖），清单写到 `evidence/asr/corpus/`（可用 `--out-dir` 覆盖），上游路径按 `Path.home()` 解析（ADR-016，无硬编码用户名）。重跑同种子产出相同清单。

## 音频引用与落盘

- `zh-base`：`audio_ref` 为 `cv:<clip_id>.wav`，由 harness `--cv-audio-dir ~/chotu_eval/clean/audio` 解析。
- `zh-num` / `zh-mix` / `zh-proper`：`audio_ref` 为 `<subset>/<subset>-NNN.wav`，由 harness `--wav-root ~/chotu_eval/diis_asr_corpus` 解析。
- 音频、切片、特征与衍生权重一律不入 git、不上云；`validate.py` 校验四份清单符合冻结 Schema。

## 许可证与授权边界

CV CC0-1.0；LtVox 上游源码 Apache-2.0，但权重训练语料含 AISHELL-3（CC BY-NC-ND 4.0），使全项目限非商业研究（ADR-010）；Genshin 语料为用户授权的本机非商业训练与研究评测来源，音频/特征/衍生权重禁入 git、禁上云（Magpie/Gemini）、禁公开分发或商用（RK-19）。见 [DEC-P4-014](../../../lifecycle/P4/04-DEVIATIONS-AND-DECISIONS.md)。
