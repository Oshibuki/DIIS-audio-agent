# EV-ASR-019 P4-V9 zh-proper 子集 E4 分次运行（human）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [运行结果](#运行结果) · [命令与原始输出](#命令与原始输出) · [结论](#结论)

## 范围

P4-V9（[#51](https://github.com/Oshibuki/DIIS-audio-agent/issues/51)）目标机 E4 分次运行证据，等级 E4。对应清单 [zh-proper.json](corpus/zh-proper.json)，来源 已授权 Genshin 7.0 CN 真人专有名词（本机非商业研究（RK-19）），标注 `human`，`digits=keep`。汇总见 [EV-ASR-011](EV-ASR-011.md)。

## 运行结果

| 指标 | 实测 |
|---|---|
| 条数 / ok / blocked | 50 / 50 / 0 |
| CER (S/D/I/N) | **0.33937** (89/338/4/1270) |
| 单条 CER p50 / p95 | 0.2222222222222222 / 0.8886710239651414 |
| 首字延迟 p50 / p95 (ms, offline) | 20.0 / 33.0 |
| 首 partial 早于音频结束 | 49/50 |
| 终态唯一=1 / final / error / 超时 | 50/50 / 50 / 0 / 0 |
| 串扰 / 模型首字准确率（观察项） | 0 / 0.74 |
| RTF (offline, 2 线程) | 0.08681 (26.89 s / 309.748 s) |

最差 3 条（如实保留，不隐去）：zh-proper-001=1.0, zh-proper-041=1.0, zh-proper-024=0.9259。

## 命令与原始输出

```bash
./scripts/acceptance/asr_e4_run.sh --manifest evidence/asr/corpus/zh-proper.json \
  --evidence-id EV-ASR-019 --model-dir <持久盘>/bilingual-zh-en-int8 \
  --wav-root ~/chotu_eval/diis_asr_corpus --cv-audio-dir ~/chotu_eval/clean/audio \
  --digits keep --yes
```

原始 stdout、结构化指标与 CPU/RTF 入 git：`evidence/asr/raw/EV-ASR-019.stdout.txt`、`EV-ASR-019-metrics.json`、`EV-ASR-019-cpu.json`；逐帧 `EV-ASR-019-events.jsonl` 不入 git。`normalizer_sha256=4a7e4abbb2dc3fd2efde369e400f745d165fdec2c798f92073428347523e0dc1`。

## 结论

`zh-proper`（human）清单中的 50 条全部解析并产出终态，CER=0.33937，RTF=0.08681（`rtf_mode=offline`），无 error、无超时、无串扰，供 [EV-ASR-011](EV-ASR-011.md) 总表与 #52 OQ-12 同集对比引用。
