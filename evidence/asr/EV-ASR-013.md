# EV-ASR-013 P4-V9 目标机 E4 实测：TEST-ASR-003 Streaming

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与实测](#判据与实测) · [命令与原始输出](#命令与原始输出) · [结论](#结论)

## 范围

P4-V9（[#51](https://github.com/Oshibuki/DIIS-audio-agent/issues/51)）目标机 E4 证据，等级 E4，对应 `docs/11` `TEST-ASR-003`（Streaming）：10 ms 帧实时喂入长音频，首 partial 早于音频结束（不需整段输入即可出字）。

## 判据与实测

- 夹具：从 `zh-base` 取 10 条时长 ≥5000 ms 且 rms ≥0.01 的长句（排除 4 条低能量/长静音异常，名单见 [EV-ASR-011](EV-ASR-011.md)「未测项与缺口」）。
- 喂入模式：`--pace realtime`（每帧 10 ms 实时时钟喂入），`--tail-silence-ms 1500` 让 endpoint 自然收尾；`--harness-opt` 透传复用 `asr_e4_run.sh`。

| 指标 | 实测 |
|---|---|
| 长句条数 | 10 |
| 每条 ≥1 partial | 10/10 |
| 首 partial 早于音频结束 | **10/10** |
| 首字延迟 p50 / p95 / mean | 1694.0 / 2013.65 / 1598.9 ms |
| 终态唯一=1 | 10/10 |

realtime 口径首字延迟约 1.6–2.0 s，反映长句起声、声学模型累积上下文与实时喂入时钟的真实流式响应；与离线加速喂入的 48/69 ms（[EV-ASR-011](EV-ASR-011.md) 延迟表）属不同喂入模式，不可混用（docs/19 禁止用 `rtf_mode=offline` 数字冒充实时延迟）。

## 命令与原始输出

```bash
export MODEL_DIR=<持久盘>/bilingual-zh-en-int8
.venv/bin/python scripts/acceptance/asr_e4_tests.py --phase long
```

原始输出：`evidence/asr/raw/EV-ASR-011-long.json`（汇总）、`EV-ASR-011.stdout.txt`（逐条 `CLIP_JSON` 含 `first_partial_rel_ms`/`first_partial_before_audio_end`）、`EV-ASR-011-metrics.json`、`EV-ASR-011-cpu.json`；`EV-ASR-011-events.jsonl` 不入 git。

## 结论

`TEST-ASR-003` **PASS**：10/10 长句在 10 ms 实时喂入下首 partial 均早于音频结束，且每条产出 ≥1 partial、终态唯一。
