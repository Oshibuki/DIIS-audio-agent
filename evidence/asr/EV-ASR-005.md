# EV-ASR-005 Claim 归属（TEST-ASR-005，E3）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [原始结果](#原始结果) · [结论](#结论)

## 范围

P4-V2（#46）的沙箱证据，等级 **E3**：真实 `diis-asr-service` 进程 + `FakeAsrEngine`，同一 ASR 会话内依次 `claim("u1")` → `finalize("u1")` → `claim("u2")` → `finalize("u2")`，验证所有 partial/final 只归属当前 utterance，串扰=0，每个 utterance 恰好一个 final。同一组断言在 P2 Mock 与真实服务上各跑一遍（`tests/contract/asr-conformance.ts::asrClaimOwnership`），native 层另有 `session_claim_ownership_has_no_crosstalk`、`session_claim_discards_frames_left_from_previous_utterance`（IDLE 残留帧不进入下一 utterance）、`session_final_is_terminal`（注入 final+partial，验证 final 后不再产出事件）与 `session_prime_rejects_mismatched_window`（校验 prime 首/末帧窗口）直接驱动 `AsrSession`。

不包含：真实 sherpa 引擎、模型权重、CER/准确率、目标机音频设备、E4 任何结论。TEST-ASR-006 的 finalize 超时与引擎崩溃恢复属于 P4-V3。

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
PASS session_claim_ownership_has_no_crosstalk
PASS session_prime_buffers_without_events_and_replays_on_claim
PASS session_claim_discards_frames_left_from_previous_utterance
PASS session_final_is_terminal
PASS session_prime_rejects_mismatched_window
21 cases, 0 failed
```

契约套件（Mock 与真实服务同一套断言）：

```text
✔ TEST-ASR-005 Mock：两 utterance 依次 claim，串扰=0
✔ TEST-ASR-005 真实服务：两 utterance 依次 claim，串扰=0
✔ 连接层未知事件类型忽略并计数
ℹ tests 48
ℹ pass 48
ℹ fail 0
```

断言细节：

- 事件序列按 utterance 严格分段：`u1` 的事件全部在 `u1` 段，`u2` 的事件全部在 `u2` 段；不存在跨段事件。
- 每个 utterance 恰好一个 `final`。
- native 层逐事件断言 `event.utterance_id == 当前 claim 的 utterance`。

## 结论

TEST-ASR-005 **PASS（E3，CI）**：串扰=0。目标机真实引擎下的归属行为仍属 E4，未在本证据中声明。
