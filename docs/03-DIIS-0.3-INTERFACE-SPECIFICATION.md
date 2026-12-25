# DIIS 0.3 接口规范

> 文档版本 0.3.1 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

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

### P1 接口冻结审查绑定说明（P0 源码事实落地）

P1 审查确认 `schemas/diis-v0.3.schema.ts` 公开接口签名与 5 个 JSON Schema **无需修改即可承载 P0 事实**，按原契约冻结；以下为实现绑定的强制解释，不改变 TS 类型签名：

1. **ASR（`ASRProvider` / `ASRSession`）**：DIIS 流式契约通过 `push(AudioFrame)` 输入帧并产出 `partial`/`final` 事件。Chotu kit 的 `AsrPort::transcribe(const PcmClip&, std::string*)` 是整段转写接口，不产出 partial hypothesis，**不得直接充当流式 `ASRSession`**。P4 在独立 ASR 模型服务进程（C++20）中直接对接 sherpa-onnx 流式 Zipformer 推理 API（现成本地基线 `bilingual-zh-en-int8`），由 `src/asr/` 的 `ASRProvider` 客户端经 UDS + 数据面桥接 `AudioFrame` 和 `AsrEvent`；`prime` 预滚、`claim` 归属、`finalize` 超时与 `release` 清理均由 DIIS ASR 会话层强制执行（见 `docs/05`）。
2. **TTS（`TTSProvider` / `TTSSession`）**：LtVox `ch8_say_utf8` 输出固定 16 kHz 单声道 PCM16（`ch8_sample_rate()` 恒为 16000），`Sink` 返回非零立即中止并返回 `-15`（取消或 Sink 失败共用该码）。独立 `diis-tts-ltvox-service` 进程桥接层必须结合 DIIS 内部取消标志区分映射：收到 DIIS 取消请求后触发 `Sink` 返回非零并归一化为正常取消（取消后零后续 `TtsEvent`）；非取消态出现 Sink/播放错误则映射为 `ErrorCode`（如 `UNAVAILABLE`/`INTERNAL`）发 `error` 事件，绝不把故障伪装成用户取消。模型加载失败、空/非法参数对应的上游负返回码（如 `-14`、`-1..-8`）映射为 `UNAVAILABLE` 或 `INVALID_ARGUMENT`（原始数值仅入脱敏日志）。取消前已回调吐出的 PCM 块已被消费方接收，交付结算按 Playback/Ledger 前沿进行，不得按「未播放」虚减（见 ADR-011 与 `evidence/p0/02`）。
3. **AudioSource / AudioFrame 与热插拔**：`generation` 在设备重开、格式或参考路径变化时递增，`discontinuity` 标记缺口，已覆盖 `TEST-AUD-004` Profile V 的断连恢复断言所需字段。Profile U（物理 USB）与 Profile V（专用 PipeWire 虚拟节点）的区分及 `NOT COVERED` 声明记录于 **audio-worker 测试日志与 Evidence 元数据**（字段 `hotplug_profile: "U_physical_usb" | "V_virtual_pipewire"`），不侵入公开 `AudioSource`/`AudioFrame` TS 类型（符合 ADR-017 接口影响约定）。
4. **LLM**：`LLMProvider` 主力实现为 `src/llm/` 通用 OpenAI 兼容 SSE 客户端（默认 `base_url` 指 Magpie `http://127.0.0.1:3425/v1`），取消经 `OpenOptions.signal`（`AbortSignal`）断开 SSE 流；`cancel()` 返回后保证不再产出任何后续 `LlmEvent`（含 `done` 与迟到 `error`）。`ProviderCapabilities.location` 为 `"cloud"`。
5. **Agent（`AgentBackendPort`）**：`approve(taskId, approvalId, "accept" | "decline")` 是进程内 DIIS 语义值；在 `AcpAgentBackend`（`src/agent/`）映射到 ACP `session/request_permission` 响应时，`"accept"` 仅映射到选项中的 `allow_once`（无该选项则回 `cancelled` 视为拒绝），`"decline"` 仅映射到 `reject_once` 或 `cancelled`，绝不回传 `allow_always`/`reject_always`。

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

Provider 接口返回的事件是进程内类型；Adapter 上总线时包装为信封，并在 **`payload` 内**补充 `provider_id`、`provider_instance_id`（P1 核查确认 `provider-events.schema.json` 将二者列为各事件 `payload` 的必填字段，信封顶层受 `additionalProperties: false` 约束不增加这两个顶层键），音频数据在 JSON 事件负载中换成 `byte_length` 与数据面引用（对应事件类型如 `tts.audio_ready`、`realtime.audio_ready`；ASR 事件携带 `start_sample`/`end_sample` 采样范围，不含 PCM）。

### AudioFrame

额外字段 source_id、generation、sequence、start_sample、end_sample（不含）、sample_rate、channels、format、discontinuity。规则：同一 source+generation 内 sequence 严格递增、sample 单调；设备重开、格式或参考路径变化时 generation+1；JSON 描述符只带 buffer_ref，不带 PCM。

## 生命周期规则

1. `open/connect` 受 AbortSignal 控制；失败不得留下后台连接。
2. 会话事件流只允许一个消费者。
3. `close` 是正常结束；`cancel` 丢弃未消费事件。两者幂等。
4. 所有队列有界；`push` 返回 backpressure 时调用方降级或丢弃并记录，禁止无限重试。
5. ASR 终态双轨（ADR-019 决策 5，P4-V7 落地）：正常路径由引擎 endpoint 规则命中产出 `final` 并使会话回 IDLE，异常/强制路径由 `finalize`（会话层超时兜底）产出 `final` 或 `error`。调用方收到与当前 claim 匹配的 `final` 即视为该 utterance 终结；迟到的同 `utterance_id` `finalize` 在服务端幂等返回且不产生第二个 `final`。每个进入终态的 utterance 终态事件恰好一个（`final` 或 `error`）。

## 错误语义

错误码见 `ErrorCode`。`retryable` 由 Adapter 判定；AUTH、INVALID_ARGUMENT、PERMISSION_DENIED 一律不可重试；RATE_LIMITED 用带抖动的指数退避。厂商原始错误仅进脱敏日志。

## 取消语义

cancel 返回即表示：本地不再产出该会话事件。它**不**表示远端已停止计费，也不表示扬声器静音。

## 能力协商

Registry.match 只接受显式 `yes`；`unknown` 按 `no` 处理。缺失能力的降级必须显式：例如 TTS 无 text_audio_alignment 时，交付按段粒度结算；Realtime 无 barge_in_signal 时只依赖本地保护性插话。

## 兼容性规则

- `protocol_version` 为 `"0.3"` 的字面常量；0.x 期间跨小版本（如 0.3 → 0.4）可破坏兼容但**必须同步变更 `protocol_version` 字符串**，同一 `protocol_version` 内严禁破坏既有字段语义或必填性。
- 消费者忽略未知事件类型并计数；生产者不得改变既有字段语义。
- `protocol_version` 不匹配时拒绝握手。
- JSON Schema 当前均为 `additionalProperties:false`，因此任何字段新增（含 optional 字段）都须在同一提交同步升级 TS 类型与 JSON Schema，并按 [兼容性策略与仓库布局规范](17-COMPATIBILITY-POLICY.md) 的 Schema 修订版本/弃用窗口规则执行（`schema_revision` 自 1 起，P2 落地握手携带）。
- 完整兼容性策略（向后兼容、弃用窗口、能力降级与跨用户名路径规范）以 [docs/17](17-COMPATIBILITY-POLICY.md) 为准。

## Mock 与契约测试

当前起点 Mock 位于 `examples/`（[ASR](../examples/mock-asr-provider.ts)、[TTS](../examples/mock-tts-provider.ts)、[LLM](../examples/mock-llm-provider.ts)、[Realtime](../examples/mock-realtime-provider.ts)、[Agent](../examples/mock-agent-provider.ts)）。P1 冻结规则：P2 将在 `src/testing/mocks/` 实现支持延迟/超时/丢帧/崩溃/部分结果/迟到事件故障注入的五类正式 Mock，并把 `examples/mock-*.ts` 改为指向 `src/testing/mocks/` 的轻量 re-export（以兼容 `validate.py` 对 `examples/mock-realtime-provider.ts` 等路径的检查与现有冒烟脚本）。P2 完成前 `examples/` 内现有 Mock 仅作接口起点参考（E3 冒烟），不得直接用于 P2 验收宣告 `TEST-CON` PASS。计划见 [contract-test-plan](../tests/contract-test-plan.md)。
