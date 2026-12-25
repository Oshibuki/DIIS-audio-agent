# EV-ASR-008 Reset（TEST-ASR-008，E3）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [原始结果](#原始结果) · [结论](#结论)

## 范围

P4-V2（#46）的沙箱证据，等级 **E3**：真实 `diis-asr-service` 进程 + `FakeAsrEngine`，`reset` 后新 utterance 不携带旧文本、旧 range 或旧 ring 残留，`reset` 幂等。同一组断言在 P2 Mock 与真实服务上各跑一遍（`tests/contract/asr-conformance.ts::asrReset`），native 层另有 `session_reset_clears_residual_text` 与 `session_reset_discards_unconsumed_ring_frames`。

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
PASS session_reset_clears_residual_text
PASS session_reset_discards_unconsumed_ring_frames
21 cases, 0 failed
```

契约套件（Mock 与真实服务同一套断言）：

```text
✔ TEST-ASR-008 Mock：reset 后新 utterance 无残留文本
✔ TEST-ASR-008 真实服务：reset 后新 utterance 无残留文本
ℹ tests 47
ℹ pass 47
ℹ fail 0
```

断言细节：

- `reset` 前 u1 的 partial/final 不进入 reset 后的事件流；reset 后仅 u2 的事件。
- reset 后恰好一个 final，归属 u2。
- `reset` 清空预滚缓冲与 ring 中未消费的帧；新 utterance 的 `range.start_sample` 从新帧开始。
- `reset` 重复调用幂等。

## 结论

TEST-ASR-008 **PASS（E3，CI）**：reset 后残留=0。目标机真实引擎下的重置行为仍属 E4，未在本证据中声明。
