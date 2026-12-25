# EV-ASR-017 P4-V9 zh-num 子集 E4 分次运行（synthetic）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [运行结果](#运行结果) · [命令与原始输出](#命令与原始输出) · [结论](#结论)

## 范围

P4-V9（[#51](https://github.com/Oshibuki/DIIS-audio-agent/issues/51)）目标机 E4 分次运行证据，等级 E4。对应清单 [zh-num.json](corpus/zh-num.json)，来源 LtVox 上游 chain_host 811d669（Apache-2.0（权重限非商业研究）），标注 `synthetic`，`digits=hanzi`。汇总见 [EV-ASR-011](EV-ASR-011.md)。

## 运行结果

| 指标 | 实测 |
|---|---|
| 条数 / ok / blocked | 50 / 50 / 0 |
| CER (S/D/I/N) | **0.13035** (31/33/6/537) |
| 单条 CER p50 / p95 | 0.09090909090909091 / 0.4091666666666666 |
| 首字延迟 p50 / p95 (ms, offline) | 22.0 / 26.549999999999997 |
| 首 partial 早于音频结束 | 50/50 |
| 终态唯一=1 / final / error / 超时 | 50/50 / 50 / 0 / 0 |
| 串扰 / 模型首字准确率（观察项） | 0 / 0.94 |
| RTF (offline, 2 线程) | 0.11825 (13.99 s / 118.309 s) |

最差 3 条（如实保留，不隐去）：zh-num-032=0.6667, zh-num-047=0.4545, zh-num-038=0.4167。

## 命令与原始输出

```bash
./scripts/acceptance/asr_e4_run.sh --manifest evidence/asr/corpus/zh-num.json \
  --evidence-id EV-ASR-017 --model-dir <持久盘>/bilingual-zh-en-int8 \
  --wav-root ~/chotu_eval/diis_asr_corpus --cv-audio-dir ~/chotu_eval/clean/audio \
  --digits hanzi --yes
```

原始 stdout、结构化指标与 CPU/RTF 入 git：`evidence/asr/raw/EV-ASR-017.stdout.txt`、`EV-ASR-017-metrics.json`、`EV-ASR-017-cpu.json`；逐帧 `EV-ASR-017-events.jsonl` 不入 git。`normalizer_sha256=4a7e4abbb2dc3fd2efde369e400f745d165fdec2c798f92073428347523e0dc1`。

## 结论

`zh-num`（synthetic）清单中的 50 条全部解析并产出终态，CER=0.13035，RTF=0.11825（`rtf_mode=offline`），无 error、无超时、无串扰，供 [EV-ASR-011](EV-ASR-011.md) 总表与 #52 OQ-12 同集对比引用。
