# EV-ASR-012 P4-V9 目标机 E4 实测：TEST-ASR-002 Final

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与实测](#判据与实测) · [命令与原始输出](#命令与原始输出) · [结论](#结论)

## 范围

P4-V9（[#51](https://github.com/Oshibuki/DIIS-audio-agent/issues/51)）目标机 E4 证据，等级 E4，对应 `docs/11` `TEST-ASR-002`（Final）与 `docs/19`「final 唯一性」双轨口径：每 utterance 终态事件（`final` + `error`）合计必须为 1；正常完成时 `final=1`、`error=0`，并记录 CER。

## 判据与实测

四子集共 350 条，全部由 `asr_e4_run.sh` 复用 V7 真引擎链路跑出；终态既可能由 sherpa endpoint 自发产出，也可能由 `asr.finalize` 兜底产出，竞争后恰一个终态事件。

| 子集 | 条数 | 终态唯一=1 | `final` | `error` | finalize 超时 | CER | 原始运行 |
|---|---|---|---|---|---|---|---|
| `zh-base` | 200 | 200/200 | 200 | 0 | 0 | 0.21017 | [EV-ASR-016.md](EV-ASR-016.md) |
| `zh-num` | 50 | 50/50 | 50 | 0 | 0 | 0.13035 | [EV-ASR-017.md](EV-ASR-017.md) |
| `zh-mix` | 50 | 50/50 | 50 | 0 | 0 | 0.33671 | [EV-ASR-018.md](EV-ASR-018.md) |
| `zh-proper` | 50 | 50/50 | 50 | 0 | 0 | 0.33937 | [EV-ASR-019.md](EV-ASR-019.md) |

- 350/350 条 `final_events=1, error_events=0`，迟到 finalize 幂等不产第二 final（`final_uniqueness` 见 [EV-ASR-011-summary.json](raw/EV-ASR-011-summary.json) 与各 `EV-ASR-016..019-metrics.json`）。
- CER 分母与 S/D/I 分解见 [EV-ASR-011](EV-ASR-011.md)「准确率总表」；`normalizer_sha256=4a7e4abbb2dc3fd2efde369e400f745d165fdec2c798f92073428347523e0dc1`。

## 命令与原始输出

```bash
.venv/bin/python scripts/acceptance/asr_e4_report.py \
  --run zh-base=EV-ASR-016=keep --run zh-num=EV-ASR-017=hanzi \
  --run zh-mix=EV-ASR-018=keep --run zh-proper=EV-ASR-019=keep \
  --out evidence/asr/raw/EV-ASR-011-summary.json
```

原始 stdout（含逐条 `CLIP_JSON` 的 `final_events`/`error_events`/`final_text`）与结构化 metrics 入 git：`evidence/asr/raw/EV-ASR-016..019.stdout.txt`、`-metrics.json`；逐帧 `*-events.jsonl` 不入 git。

## 结论

`TEST-ASR-002` **PASS**：350/350 条终态事件恰为 1（`final=1, error=0`, finalize 超时 0），并按冻结口径记录四子集 CER。
