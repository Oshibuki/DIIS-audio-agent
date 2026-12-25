# EV-ASR-007 Release（TEST-ASR-007，E3）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [原始结果](#原始结果) · [结论](#结论)

## 范围

P4-V2（#46）的沙箱证据，等级 **E3**：真实 `diis-asr-service` 进程 + `FakeAsrEngine`，已 claim 的 utterance 在 `release` 后不再产出任何事件，重复 `release` 幂等，释放后 `push` 被忽略、`finalize` 被拒绝。同一组断言在 P2 Mock 与真实服务上各跑一遍（`tests/contract/asr-conformance.ts::asrRelease`），native 层另有 `session_release_stops_events_and_is_idempotent` 与 `session_release_ignores_other_utterance`。

不包含：真实 sherpa 引擎、模型权重、CER/准确率、目标机音频设备、E4 任何结论。

## 环境

沙箱 Linux（见 [EV-ENV-001](../environment/EV-ENV-001.md)）：C++20 / CMake / Ninja / g++，Node 24，无 sherpa、无模型、无声卡。构建开关 `DIIS_BUILD_MODEL_SERVICES=ON`；`DIIS_BUILD_SHERPA_ASR` 固定 OFF。

## 原始结果

复现命令：

```bash
npm run test:native:model-services
npm run test:contract
```

native `diis_asr_tests`：

```text
PASS session_release_stops_events_and_is_idempotent
PASS session_release_ignores_other_utterance
20 cases, 0 failed
```

契约套件（Mock 与真实服务同一套断言）：

```text
✔ TEST-ASR-007 Mock：release 后该 utterance 不再产出事件
✔ TEST-ASR-007 真实服务：release 后该 utterance 不再产出事件
ℹ tests 47
ℹ pass 47
ℹ fail 0
```

断言细节：

- `release` 前的 partial 保留；`release` 后的两次 `push` 不产出事件。
- `release` 重复调用幂等；释放不匹配的 utterance 不改变状态。
- `release` 后 `finalize` 返回 `Rejected`，`final_count` 不增加，`error_count=0`。

## 结论

TEST-ASR-007 **PASS（E3，CI）**：release 后后续事件=0。目标机真实引擎下的释放行为仍属 E4，未在本证据中声明。
