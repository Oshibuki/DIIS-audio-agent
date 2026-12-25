# EV-ASR-016 P4-V9 zh-base 子集 E4 分次运行（human）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [运行结果](#运行结果) · [命令与原始输出](#命令与原始输出) · [结论](#结论)

## 范围

P4-V9（[#51](https://github.com/Oshibuki/DIIS-audio-agent/issues/51)）目标机 E4 分次运行证据，等级 E4。对应清单 [zh-base.json](corpus/zh-base.json)，来源 Common Voice zh-CN clean 池（CC0-1.0），标注 `human`，`digits=keep`。汇总见 [EV-ASR-011](EV-ASR-011.md)。

## 运行结果

| 指标 | 实测 |
|---|---|
| 条数 / ok / blocked | 200 / 200 / 0 |
| CER (S/D/I/N) | **0.21017** (453/100/5/2655) |
| 单条 CER p50 / p95 | 0.15384615384615385 / 1.0 |
| 首字延迟 p50 / p95 (ms, offline) | 48.0 / 69.0 |
| 首 partial 早于音频结束 | 196/200 |
| 终态唯一=1 / final / error / 超时 | 200/200 / 200 / 0 / 0 |
| 串扰 / 模型首字准确率（观察项） | 0 / 0.695 |
| RTF (offline, 2 线程) | 0.10626 (113.76 s / 1070.603 s) |

最差 3 条（如实保留，不隐去）：zh-base-007=1.0, zh-base-012=1.0, zh-base-018=1.0。

## 命令与原始输出

```bash
./scripts/acceptance/asr_e4_run.sh --manifest evidence/asr/corpus/zh-base.json \
  --evidence-id EV-ASR-016 --model-dir <持久盘>/bilingual-zh-en-int8 \
  --wav-root ~/chotu_eval/diis_asr_corpus --cv-audio-dir ~/chotu_eval/clean/audio \
  --digits keep --yes
```

原始 stdout、结构化指标与 CPU/RTF 入 git：`evidence/asr/raw/EV-ASR-016.stdout.txt`、`EV-ASR-016-metrics.json`、`EV-ASR-016-cpu.json`；逐帧 `EV-ASR-016-events.jsonl` 不入 git。`normalizer_sha256=4a7e4abbb2dc3fd2efde369e400f745d165fdec2c798f92073428347523e0dc1`。

## 结论

`zh-base`（human）清单中的 200 条全部解析并产出终态，CER=0.21017，RTF=0.10626（`rtf_mode=offline`），无 error、无超时、无串扰，供 [EV-ASR-011](EV-ASR-011.md) 总表与 #52 OQ-12 同集对比引用。
