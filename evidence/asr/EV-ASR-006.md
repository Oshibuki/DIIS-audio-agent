# EV-ASR-006 Finalize 超时（TEST-ASR-006，E3）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [原始结果](#原始结果) · [结论](#结论)

## 范围

P4-V3（#47）的沙箱证据，等级 **E3**：真实 `diis-asr-service` 进程 + `FakeAsrEngine --no-final`（永不产出 final），经 UDS 控制面与 memfd 数据面执行 `claim → push → finalize`，验证：

- `asr.finalize` 在 3 s ± 0.5 s 内产出 `asr.error`（`TIMEOUT`，`retryable=true`）；
- 超时后没有迟到 `final`；
- 该已 claim 的 utterance 恰有一个 terminal 事件（一个 `error`，零个 `final`）。

同一组断言由 `tests/contract/asr-conformance.ts::asrFinalizeTimeout` 驱动真实 `src/asr/` 客户端；native 层由 `session_finalize_timeout_emits_one_error_and_no_late_final` 直接驱动 `AsrSession`（`abort_finalize` 重置引擎、丢弃 utterance、后续 push 忽略）。

不包含：真实 sherpa 引擎、模型权重、CER/准确率、目标机音频设备、E4 任何结论。引擎崩溃重连是独立的行为断言补充，见 [EV-ASR-006-RECOVERY](EV-ASR-006-RECOVERY.md)，不属于本 TEST。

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
PASS session_finalize_timeout_emits_one_error_and_no_late_final
22 cases, 0 failed
```

契约套件（真实服务）：

```text
✔ TEST-ASR-006 真实服务：finalize 3 s 超时返回 TIMEOUT error 且无迟到 final (3269.372277ms)
ℹ tests 51
ℹ pass 51
ℹ fail 0
```

断言细节：

- 实测 3269 ms，落在 3000 ms ± 500 ms 内。
- 事件流中 terminal 事件数 = 1，类型为 `error`；`error.code == "TIMEOUT"`。
- `final` 数 = 0；超时后额外等待 250 ms，无迟到 final。
- native 断言 `stats.finalize_timeout_count == 1`、`stats.final_count == 0`；超时后的 push 返回 `Ignored` 且不产出事件。

## 结论

TEST-ASR-006 **PASS（E3，CI，P4-V3 #47）**。目标机真实引擎下的超时行为仍属 E4，未在本证据中声明。
