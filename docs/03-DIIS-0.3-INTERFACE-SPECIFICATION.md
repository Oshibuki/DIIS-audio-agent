# DIIS 0.3 接口规范

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[接口总览](#接口总览) · [事件信封字段](#事件信封字段) · [生命周期规则](#生命周期规则) · [错误语义](#错误语义) · [取消语义](#取消语义) · [能力协商](#能力协商) · [兼容性规则](#兼容性规则) · [Mock 与契约测试](#mock-与契约测试)

规范性定义：[diis-v0.3.schema.ts](../schemas/diis-v0.3.schema.ts)。冲突时以 TS 与 JSON Schema 为准并提 ADR。

## 接口总览

| 接口 | 职责 | 关键约束 |
|---|---|---|
| AudioSource / AudioFrame / AudioFormat / AudioClock | 数据面与时间轴 | 有界；丢帧必须置 discontinuity |
| AECProvider | 回声消除与证据 | 必须输出 AecObservation |
| ASRProvider / ASRSession | 流式识别 | prime/claim/finalize/release/reset |
| TTSProvider / TTSSession | 流式合成 | segment + revision；取消后零事件 |
| LLMProvider | 文本推理 | AbortSignal 与 timeout |
| RealtimeSpeechProvider / RealtimeSession | 端到端语音 | **不继承** ASR/TTS |
| TurnDecisionProvider | 插话裁决 | fail-closed |
| ConversationOrchestrator | Turn 与 Context | 权威对话状态 |
| PlaybackController | 唯一设备写入方 | ownerToken 租约 |
| DeliveryLedger | Heard/Uncertain/Unheard | settle 幂等 |
| AgentBackendPort / AgentGateway | 后台任务 | 独立生命周期 |
| ProviderRegistry / ProviderCapabilities / ProviderSwitchingManager / FallbackPolicy | 插件治理 | 能力协商 |
| ResourceMonitor | RSS/PSS 与队列 | 过载信号 |

## 事件信封字段

| 字段 | 类型 | 说明 |
|---|---|---|
| protocol_version | "0.3" | 主次版本 |
| event_id | string | 全局唯一，用于去重 |
| correlation_id | string | 贯穿一个 Turn 或任务 |
| session_id | string | 会话 |
| epoch | uint | fencing；小于当前值的事件丢弃并计数 |
| monotonic_timestamp_ns | 十进制字符串 | CLOCK_MONOTONIC；不得用 wall clock 对齐音频 |

Schema：[event-envelope](../schemas/event-envelope.schema.json)、[audio-frame](../schemas/audio-frame.schema.json)、[provider-events](../schemas/provider-events.schema.json)、[conversation-events](../schemas/conversation-events.schema.json)、[agent-events](../schemas/agent-events.schema.json)。

Provider 接口返回的事件是进程内类型；Adapter 上总线时包装为信封，补充 provider_id、provider_instance_id，音频数据换成 byte_length 与数据面引用。

### AudioFrame

额外字段 source_id、generation、sequence、start_sample、end_sample（不含）、sample_rate、channels、format、discontinuity。规则：同一 source+generation 内 sequence 严格递增、sample 单调；设备重开、格式或参考路径变化时 generation+1；JSON 描述符只带 buffer_ref，不带 PCM。

## 生命周期规则

1. `open/connect` 受 AbortSignal 控制；失败不得留下后台连接。
2. 会话事件流只允许一个消费者。
3. `close` 是正常结束；`cancel` 丢弃未消费事件。两者幂等。
4. 所有队列有界；`push` 返回 backpressure 时调用方降级或丢弃并记录，禁止无限重试。

## 错误语义

错误码见 `ErrorCode`。`retryable` 由 Adapter 判定；AUTH、INVALID_ARGUMENT、PERMISSION_DENIED 一律不可重试；RATE_LIMITED 用带抖动的指数退避。厂商原始错误仅进脱敏日志。

## 取消语义

cancel 返回即表示：本地不再产出该会话事件。它**不**表示远端已停止计费，也不表示扬声器静音。

## 能力协商

Registry.match 只接受显式 `yes`；`unknown` 按 `no` 处理。缺失能力的降级必须显式：例如 TTS 无 text_audio_alignment 时，交付按段粒度结算；Realtime 无 barge_in_signal 时只依赖本地保护性插话。

## 兼容性规则

- 0.x 期间次版本可破坏兼容；新增可选字段为兼容变更。
- 消费者忽略未知事件类型并计数；生产者不得改变既有字段语义。
- protocol_version 不匹配时拒绝握手。
- Schema 当前 `additionalProperties:false`，新增字段须同步升级 Schema。

## Mock 与契约测试

Mock 位于 `examples/`（[ASR](../examples/mock-asr-provider.ts)、[TTS](../examples/mock-tts-provider.ts)、[LLM](../examples/mock-llm-provider.ts)、[Realtime](../examples/mock-realtime-provider.ts)、[Agent](../examples/mock-agent-provider.ts)）。计划见 [contract-test-plan](../tests/contract-test-plan.md)。
