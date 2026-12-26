# 状态机

> 文档版本 0.5.2 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[AudioSource](#audiosource) · [ASR Session](#asr-session) · [AEC](#aec) · [Barge-in](#barge-in) · [TTS Generation](#tts-generation) · [Playback](#playback) · [Delivery Ledger](#delivery-ledger) · [Conversation Turn](#conversation-turn) · [Realtime Session](#realtime-session) · [Provider Switching](#provider-switching) · [Agent Task](#agent-task) · [Barge-in 强制规则](#barge-in-强制规则)

未列出的 (状态, 事件) 组合一律为非法转换：忽略并记录，计数口径以各状态机小节为准，绝不隐式跳转。超时值为 Proposed 初值，须在对应阶段实测后冻结。测试定义见 [验收规范](11-ACCEPTANCE-TEST-SPECIFICATION.md)。

## AudioSource

**States**：CLOSED、OPENING、CAPTURING、RECOVERING、FAILED。**Events** 见图中标注。

```mermaid
stateDiagram-v2
  CLOSED --> OPENING: open
  OPENING --> CAPTURING: ready
  CAPTURING --> RECOVERING: device_lost
  RECOVERING --> CAPTURING: reopened(generation+1)
  RECOVERING --> FAILED: retries_exhausted
  CAPTURING --> CLOSED: close
  FAILED --> CLOSED: close
```

| 项 | 规定 |
|---|---|
| 显式非法转换 | CLOSED→CAPTURING；FAILED→CAPTURING |
| Timeout | open 5 s |
| Retry | 退避 0.5→8 s，最多 6 次 |
| Cancel | close 任意状态可达 |
| Failure Recovery | 设备重现后新 generation；旧帧拒绝。P1 审查补充：PipeWire 节点重现事件（registry/global add 或目标 `node.name` 恢复）到达时**立即触发重连尝试**，退避计时器仅作无事件轮询兜底——确保 ADR-017 Profile V 缺席 ≥2 s 后的恢复延迟稳定 ≤5 s |
| Test Cases | TEST-AUD-001, TEST-AUD-004, TEST-AUD-005 |

## ASR Session

**States**：IDLE、PRIMED、CLAIMED、FINALIZING、CLOSED。**Events** 见图中标注。

```mermaid
stateDiagram-v2
  IDLE --> PRIMED: prime
  IDLE --> CLAIMED: claim
  PRIMED --> PRIMED: prime
  PRIMED --> CLAIMED: claim
  CLAIMED --> FINALIZING: finalize
  CLAIMED --> IDLE: endpoint final
  FINALIZING --> IDLE: final
  FINALIZING --> IDLE: timeout
  CLAIMED --> IDLE: release
  IDLE --> IDLE: reset
  PRIMED --> IDLE: reset
  CLAIMED --> IDLE: reset
  FINALIZING --> IDLE: reset
  IDLE --> CLOSED: close
  PRIMED --> CLOSED: close
  CLAIMED --> CLOSED: close
  FINALIZING --> CLOSED: close
```

| 项 | 规定 |
|---|---|
| 显式非法转换 | 未 claim 就 finalize；CLOSED 后 push；CLAIMED/FINALIZING 下 claim |
| reset / close | reset 从任意非 CLOSED 状态回到 IDLE（幂等）；close 从任意状态幂等进入 CLOSED；PRIMED 下 `prime` 重新武装预滚、`push` 继续填充预滚；CLAIMED 下正常路径由引擎 endpoint 直接产出 `final` 回 IDLE，`finalize` 为强制/兜底路径 |
| Endpoint 断句 | CLAIMED 下引擎 endpoint 规则命中即产出 `final` 并回 IDLE（`CLAIMED --> IDLE: endpoint final`）；同批后续 hypothesis 丢弃，迟到同 `utterance_id` 的 finalize 幂等返回 `final` ack，不产生第二个 final（P4-V7 起） |
| Timeout | finalize 3 s（±0.5 s）；超时从 FINALIZING 回 IDLE，产出 `TIMEOUT` error，不产出迟到 final |
| Retry | 流断开按 100 ms 退避重建一次，用预滚缓冲 prime 并重放已推帧；重连失败即失败态，不无限重试 |
| Cancel | cancel→CLOSED，零后续事件；cancel 是客户端本地语义，不存在 `asr.cancel` 控制消息 |
| Failure Recovery | 超时丢弃 utterance，提示复述；正常路径由 endpoint final 收尾、异常/强制路径由 finalize 兜底，竞争时该 utterance 恰有一个 final 或一个 error（release 为显式放弃，不产出 terminal） |
| Test Cases | TEST-ASR-002, TEST-ASR-004, TEST-ASR-005, TEST-ASR-006, TEST-ASR-007, TEST-ASR-008 |

## AEC

**States**：UNAVAILABLE、ADAPTING、CONVERGED、DEGRADED。**Events** 见图中标注。

```mermaid
stateDiagram-v2
  UNAVAILABLE --> ADAPTING: reference_attached
  ADAPTING --> CONVERGED: converged
  CONVERGED --> DEGRADED: reference_gap|drift
  DEGRADED --> ADAPTING: reset(reverse_generation+1)
  CONVERGED --> ADAPTING: device_change
  ADAPTING --> UNAVAILABLE: failure
  DEGRADED --> UNAVAILABLE: failure
```

| 项 | 规定 |
|---|---|
| 显式非法转换 | UNAVAILABLE→CONVERGED（跳过自适应） |
| Timeout | 收敛 10 s 否则 DEGRADED |
| Retry | reset 最多 3 次/分钟 |
| Cancel | reset 可随时 |
| Failure Recovery | 不可用时启用保护策略 |
| Test Cases | TEST-BRG-003, TEST-BRG-004, TEST-BRG-006 |

## Barge-in

**States**：DISARMED、ARMED、CANDIDATE、STOPPING、SILENT。**Events** 见图中标注。

```mermaid
stateDiagram-v2
  DISARMED --> ARMED: playback_started&aec_converged
  ARMED --> CANDIDATE: near_end
  CANDIDATE --> ARMED: evidence_lost
  CANDIDATE --> STOPPING: gate_ok
  STOPPING --> SILENT: physical_silence
  ARMED --> DISARMED: aec_not_converged
  SILENT --> DISARMED: playback_started
```

| 项 | 规定 |
|---|---|
| 显式非法转换 | DISARMED→STOPPING（自动）；stop accepted 直接视为 SILENT |
| Timeout | CANDIDATE 1 s；STOPPING 2 s 告警 |
| Retry | stop 可重发（幂等） |
| Cancel | 证据丢失即回 ARMED |
| Failure Recovery | 静音无法确认则标 estimated，内容记 UNCERTAIN |
| Test Cases | TEST-BRG-001..008 |

## TTS Generation

**States**：IDLE、GENERATING、COMPLETE、CANCELLED、FAILED。**Events** 见图中标注。

```mermaid
stateDiagram-v2
  IDLE --> GENERATING: speak
  GENERATING --> COMPLETE: segment_done
  GENERATING --> CANCELLED: cancel
  GENERATING --> GENERATING: revision
  GENERATING --> FAILED: error
  COMPLETE --> GENERATING: speak
```

| 项 | 规定 |
|---|---|
| 显式非法转换 | CANCELLED→GENERATING；已 SUBMITTED 段接受 revision |
| Timeout | 首包 3 s；块间 2 s |
| Retry | 仅未提交任何音频的段可重试 |
| Cancel | session 级 `cancel()` 返回后进入终止态并**零后续 `TtsEvent`**（幂等）；段内取消后已吐出的 PCM 块不回滚声称未播，由 Playback/Ledger 按已提交/已播放前沿结算 |
| Segment Done 与 Revision（P5 规格补充，语义细化不改迁移图） | `segment_done` 仅在收到 `final=true` 的最新有效 revision 音频全部产出后发一次（携该 revision）；`final=false` 的 revision 发 `audio` 但不发 `segment_done`。revision 替换（`GENERATING→GENERATING`）仅限该段尚未发出任何 `audio` 前，已发出 `audio` 后的更高 revision 由 `speak` reject 且不触发状态迁移；`speak` 参数错误由 Promise reject 表达，不发 `error` 事件（详见 [docs/20](20-TTS-PROVIDER-DESIGN.md) 与 ADR-020） |
| Failure Recovery | 切备用 TTS 从下一段开始。P1 审查补充（LtVox）：`ch8_say_utf8` 的 `-15`（Sink 非零返回）必须结合内部取消标志区分映射——DIIS 主动取消映射为进入 `CANCELLED` 且不额外发错误事件；非取消态的 `-15`（真实 Sink 故障）与 `-14`（模型无效）等映射为 `error` 事件进入 `FAILED`，重试仅限未向播放层提交任何音频的段 |
| Test Cases | TEST-TTS-001, TEST-TTS-003, TEST-TTS-005 |

## Playback

**States**：IDLE、STAGING、PLAYING、STOPPING、DRAINING、SETTLED。**Events** 见图中标注。

```mermaid
stateDiagram-v2
  IDLE --> STAGING: begin
  STAGING --> PLAYING: watermark
  PLAYING --> STOPPING: stop
  STOPPING --> DRAINING: accepted
  PLAYING --> DRAINING: eos
  DRAINING --> SETTLED: drained
  STAGING --> SETTLED: stop
```

| 项 | 规定 |
|---|---|
| 显式非法转换 | SETTLED→PLAYING（须新事务）；非 owner 写入 |
| Timeout | DRAINING 2 s |
| Retry | 不重放已提交数据 |
| Cancel | stop 幂等 |
| Failure Recovery | 设备丢失：按最后前沿结算 |
| Test Cases | TEST-BRG-007, TEST-BRG-008, TEST-DLV-005, TEST-DLV-006 |

## Delivery Ledger

**States**：OPEN、RECORDING、SETTLING、SETTLED。**Events** 见图中标注。

```mermaid
stateDiagram-v2
  OPEN --> RECORDING: record
  RECORDING --> RECORDING: record
  RECORDING --> SETTLING: playback_settled
  SETTLING --> SETTLED: persisted
  OPEN --> SETTLED: abort
```

| 项 | 规定 |
|---|---|
| 显式非法转换 | SETTLED 后 record 或改判 |
| Timeout | settle 3 s |
| Retry | 持久化重试 3 次 |
| Cancel | 取消也必须结算 |
| Failure Recovery | 崩溃恢复：未结算段记 UNCERTAIN |
| Test Cases | TEST-DLV-001..006 |

## Conversation Turn

**States**：IDLE、LISTENING、THINKING、RESPONDING、CANCELLING、DONE。**Events** 见图中标注。

```mermaid
stateDiagram-v2
  IDLE --> LISTENING: speech_started
  LISTENING --> THINKING: final
  THINKING --> RESPONDING: first_output
  RESPONDING --> DONE: done
  THINKING --> CANCELLING: cancel
  RESPONDING --> CANCELLING: bargein
  CANCELLING --> DONE: cancelled
```

| 项 | 规定 |
|---|---|
| 显式非法转换 | DONE→RESPONDING；两个 Turn 同时持有播放租约 |
| Timeout | THINKING 15 s |
| Retry | 生成失败且无任何提交音频时重试一次 |
| Cancel | 级联取消 LLM/TTS；不取消 Agent |
| Failure Recovery | 新 Turn 可立即开始，旧播放独立结算 |
| Test Cases | TEST-CON-006, TEST-DLV-006 |

## Realtime Session

**States**：DISCONNECTED、CONNECTING、READY、RESPONDING、DRAINING、RESUMING、FAILED。**Events** 见图中标注。

```mermaid
stateDiagram-v2
  DISCONNECTED --> CONNECTING: connect
  CONNECTING --> READY: setup_ok
  READY --> RESPONDING: audio_out
  RESPONDING --> READY: turn_idle|interrupted
  READY --> DRAINING: going_away
  RESPONDING --> DRAINING: going_away
  DRAINING --> RESUMING: closed
  READY --> RESUMING: socket_error
  RESUMING --> READY: resumed
  RESUMING --> FAILED: resume_failed
  FAILED --> DISCONNECTED: fallback
```

| 项 | 规定 |
|---|---|
| 显式非法转换 | FAILED→READY（须新会话） |
| Timeout | connect 8 s；resume 5 s |
| Retry | resume 最多 3 次退避 |
| Cancel | cancel 关闭连接并 epoch+1 |
| Failure Recovery | 新会话注入摘要或降级 Route A |
| Test Cases | TEST-LIVE-001..009 |

## Provider Switching

**States**：IDLE、CHECKING、PREPARING、DRAINING、COMMITTED、ROLLED_BACK、FAILED。**Events** 见图中标注。

```mermaid
stateDiagram-v2
  IDLE --> CHECKING: request
  CHECKING --> PREPARING: compatible
  CHECKING --> ROLLED_BACK: incompatible
  PREPARING --> DRAINING: ready
  PREPARING --> ROLLED_BACK: error
  DRAINING --> COMMITTED: settled
  DRAINING --> ROLLED_BACK: timeout
  COMMITTED --> IDLE: ack
  ROLLED_BACK --> IDLE: ack
  ROLLED_BACK --> FAILED: old_unhealthy
```

| 项 | 规定 |
|---|---|
| 显式非法转换 | 并发第二个事务；未 DRAINING 即 COMMITTED |
| Timeout | PREPARING 8 s；DRAINING 5 s |
| Retry | 不自动重试，由 Fallback 决定 |
| Cancel | 提交前可取消 |
| Failure Recovery | 新旧都不可用→FAILED 并告知用户 |
| Test Cases | TEST-SW-001..008 |

## Agent Task

**States**：CREATED、AWAITING_APPROVAL、ACTIVE、CANCELLING、SUCCEEDED、FAILED、CANCELLED、TIMED_OUT。**Events** 见图中标注。

```mermaid
stateDiagram-v2
  CREATED --> ACTIVE: activate
  CREATED --> AWAITING_APPROVAL: needs_approval
  ACTIVE --> AWAITING_APPROVAL: needs_approval
  AWAITING_APPROVAL --> ACTIVE: accept
  AWAITING_APPROVAL --> CANCELLED: decline
  ACTIVE --> SUCCEEDED: success
  ACTIVE --> FAILED: error
  ACTIVE --> CANCELLING: cancel
  CANCELLING --> CANCELLED: stopped
  ACTIVE --> TIMED_OUT: deadline
  AWAITING_APPROVAL --> TIMED_OUT: deadline
```

| 项 | 规定 |
|---|---|
| 显式非法转换 | 任何终态→其他；语音打断直接改任务状态 |
| Timeout | 审批 10 min 默认拒绝；任务按 spec |
| Retry | 有副作用的任务不自动重试 |
| Cancel | cancel 宽限 5 s 后终止进程组 |
| Failure Recovery | 网关重启后在途任务记 FAILED |
| Test Cases | TEST-AGT-001..008 |

## Barge-in 强制规则

1. AEC 保护失败时，不允许裸 VAD 自动强制打断。
2. AEC unavailable 时执行保护策略 explicit_stop_only：仅按键/UI 显式停止。
3. Reference Gap 抑制自动打断。
4. Near-end Unknown 不是充分证据。
5. Reverse Generation Mismatch 拒绝旧证据。
6. stop accepted 不等于物理静音。
7. 已提交设备的数据不得假装撤回。
8. 新 Turn 可开始，旧播放独立结算。
9. Provider 打断事件不能替代本地 Playback Controller 执行结果。

分别测量：Detection Latency、Stop Accepted Latency、Physical Silence Latency、False Interruption Rate、Missed Interruption Rate。参考实现见 [barge-in-gate-example](../examples/barge-in-gate-example.ts)。
