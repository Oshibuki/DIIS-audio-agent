# EV-ASR-015 P4-V9 目标机 E4 实测：TEST-ASR-009 ASR 切换契约

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与实测](#判据与实测) · [命令与原始输出](#命令与原始输出) · [结论](#结论)

## 范围

P4-V9（[#51](https://github.com/Oshibuki/DIIS-audio-agent/issues/51)）目标机 E4 证据，等级 E4，对应 `docs/11` `TEST-ASR-009`（ASR 切换契约）：前置条件「两个实现」，操作步骤「utterance 边界切换」，预期「无丢失无重复」，量化通过条件「utterance 丢失=0、重复=0」。

## 判据与实测

- 两个实现：`--engine fake`（`FakeAsrEngine`）与 `--engine sherpa`（`SherpaOnlineEngine`），经同一 `diis-asr-service` 二进制与 `IAsrEngine` 注入接缝切换（进程边界重启服务，切换点落在 utterance 边界）。
- 夹具：`zh-num` 前 10 条；前 5 条由 fake 服务处理，后 5 条由 sherpa 服务处理，两服务顺序运行、各自 UDS socket 与 0700 临时目录。

| 指标 | 实测 | 阈值 |
|---|---|---|
| utterance 总数 | 10 | — |
| 终态唯一（每个 utterance `final`+`error`=1） | 10/10 | — |
| utterance 丢失 | **0** | =0 |
| utterance 重复（终态计数≠1） | **0** | =0 |
| 串扰（事件 `utterance_id` 不在 claim 集合） | **0** | =0 |

每个 utterance_id（`zh-num-001..010`）恰有一个 `final`、零 `error`，无跨实现重复或丢失。

## 命令与原始输出

```bash
export MODEL_DIR=<持久盘>/bilingual-zh-en-int8
.venv/bin/python scripts/acceptance/asr_e4_tests.py --phase switch
```

原始输出：`evidence/asr/raw/EV-ASR-015-switch.json`（汇总）、`EV-ASR-015-fake.stdout.txt` / `EV-ASR-015-sherpa.stdout.txt`；逐帧 `EV-ASR-015-{fake,sherpa}-events.jsonl` 不入 git。

## 结论

`TEST-ASR-009` **PASS**：在 utterance 边界从 fake 切到 sherpa 两个实现，10/10 utterance 终态唯一，丢失=0、重复=0、串扰=0，证明 `IAsrEngine` 注入接缝支持实现切换且不破坏事件契约。
