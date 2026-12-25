# Gemini Live Adapter 设计

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[重要现状：两套 API](#重要现状两套-api) · [事实表](#事实表) · [未能确认（不得编造）](#未能确认不得编造) · [错误映射](#错误映射) · [事件映射](#事件映射) · [连接、断线、恢复](#连接断线恢复) · [交付结算与防重复回答](#交付结算与防重复回答) · [Context 不可迁移时](#context-不可迁移时) · [安全与隐私](#安全与隐私) · [计费控制](#计费控制) · [P9 实测清单](#p9-实测清单)

Gemini 是**可选** Provider。查询日期 2026-12-25；等级 E1（官方文档），除注明外**未经任何真实 API 调用验证**。Google 模型与接口变化很快，P9 开始时必须重新核对本章。**P1 复核注记**：P0 未配置 Gemini Key，ADR-007 在 P1 裁决为「维持原则方向、显式延期至 P9 入口复查官方资料后终裁」（非 P1 阻塞 ADR），终裁前不得把本文任一具体模型名或传输接口当作已冻结实现前提。

## 重要现状：两套 API

2026-12-16 发布 `gemini-live-1`（GA）、`gemini-live-duplex-1` 与 Live Interactions API（v1beta，可能变化）。原 BidiGenerateContent 仍可用。

| 项 | BidiGenerateContent | Live Interactions |
|---|---|---|
| 模型 | gemini-live-1、gemini-3.8-live、gemini-3.8-live-extended-thinking、gemini-4-live 等 | gemini-live-1、gemini-live-duplex-1 |
| 传输 | 有状态 WSS | WebRTC 或 WSS `/v1beta/interactions/live` |
| 端点 | `wss://generativelanguage.googleapis.com/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent` | REST 创建 interaction 后 connect |
| 恢复 | sessionResumption handle | 同一 interaction.id 重连，客户端发起 |
| 存储 | 按账户日志设置（待核实） | 要求 store:false |

决策见 [ADR-007](../adr/ADR-007-GEMINI-TRANSPORT.md)：服务端 WebSocket；不用 WebRTC 传输（它自带采集与回声处理，会绕过 DIIS Audio Runtime）。

## 事实表

| ID | 结论 | 适用 | 来源 | 验证状态 |
|---|---|---|---|---|
| G-01 | 输入 16-bit PCM 小端 16 kHz；输出 24 kHz | 两套 API | S1,S2,S4 | E1 |
| G-02 | Bidi：纯音频会话上限 15 分钟，可用上下文压缩延长；单连接约 10 分钟 | Bidi | S3 | E1 |
| G-03 | Bidi：结束前发 GoAway（含 timeLeft）；resumption token 在会话终止后 2 小时有效 | Bidi | S3 | E1；见 OQ-04 |
| G-04 | Bidi：VAD 打断会取消生成，历史仅保留已发送给客户端的内容，并取消挂起的函数调用（给出 ID） | Bidi | S2 | E1 |
| G-05 | 支持输入与输出转录；输入转录支持 custom_vocabulary | Bidi 3.8 | S2 | E1 |
| G-06 | 自动 VAD 可配置灵敏度、prefix padding、静音时长，亦可关闭改发 activityStart/End | Bidi | S2 | E1 |
| G-07 | 暂停音频超过约 1 秒应发 audioStreamEnd | Bidi | S2 | E1 |
| G-08 | 原生音频模型只支持 AUDIO 响应模态，文本取自输出转录 | Bidi | S2 | E1 |
| G-09 | 3.8 Live 支持 NON_BLOCKING 异步函数调用；各模型行为不同 | Bidi | S2 | E1 |
| G-10 | Extended Thinking 下 turnComplete 不代表会话空闲，应看 interaction_status | 3.8 ET | S2 | E1 |
| G-11 | Interactions：事件 output.interrupted、output.audio.start/append/stop、output.transcript.*、function_call、interaction.requires_reconnection | live-1 | S4 | E1 |
| G-12 | duplex-1 **不发** output.interrupted；须持续发送静音保活；空闲 60 秒超时 | duplex-1 | S4 | E1 |
| G-13 | Interactions 单连接最长约 60 分钟；内存会话最长 24 小时，断开后 live-1 保留最多 1 小时，不跨任务重启 | Interactions | S4 | E1 |
| G-14 | Interactions 临时令牌默认 30 分钟、最长 20 小时；长期 API Key 不应进客户端 | Interactions | S4 | E1 |
| G-15 | gemini-live-1 输入上限 131,072、输出 65,536 token | live-1 | S5 | E1（检索摘录） |
| G-16 | 付费价（每百万 token）：音频输入 3.00 美元、输出 12.00 美元；文本 0.75/4.50 美元；另列免费层 | live-1 | S5 | E1（检索摘录），价格易变 |
| G-17 | 原生音频 Live 模型上下文 128k | Bidi native audio | S2 | E1 |
| G-18 | 免费服务的内容会用于改进产品且可能人工审阅；付费服务不用于改进产品，但会限期记录用于滥用检测 | Gemini API | S6 | E1（2025-12-18 版归档页） |
| G-19 | 条款要求 18 岁以上，面向专业/商业用途；仅可在可用地区使用 | Gemini API | S6,S7 | E1 |

| G-20 | 配置完成后 120 秒无客户端消息（或无模型输出）即以 close 1008 断开，**无 GoAway**；WebSocket ping/pong 不重置计时 | Bidi | S9 | E1 |
| G-21 | close code：1000 正常；1006 异常断网；1007 参数或帧非法（不可原样重试）；1008 鉴权/权限/超时/句柄并发冲突；1011 配额或服务端错误；live-1 超过 GoAway 期限为 1011 | Bidi | S9 | E1 |

来源：

- S1 https://ai.google.dev/gemini-api/docs/live-api
- S2 https://ai.google.dev/gemini-api/docs/live-api/capabilities
- S3 https://ai.google.dev/gemini-api/docs/live-api/session-management
- S4 https://aistudio.google.com/docs/live-api/live-interactions
- S5 https://aistudio.google.com/docs/models/gemini-live-1
- S6 https://ai.google.dev/gemini-api/terms-archive/terms_12_18_25
- S7 https://aistudio.google.com/docs/available-regions
- S9 https://aistudio.google.com/docs/api-errors
- S8 https://aistudio.google.com/docs/changelog （发布记录；2026-12-16 条目经检索摘录获得）

## 未能确认（不得编造）

- 当前项目层级的配额（RPM/TPM/并发会话）：仅见第三方转述，**未采信**，P9 在账户控制台记录。
- 错误码与 close code 仅有文档依据（S9），实际行为未验证。
- 中文（普通话）在 live-1 上的实际质量与时延：E0。duplex-1 文档称以英语为优化目标，故不作中文首选。
- 网络要求：需可直连上述 WSS 域名；代理环境行为 E0。目标地区须按 S7 核对；检索到的清单片段含日本、新加坡、台湾，未见中国大陆与香港，须复核原页。

## 错误映射
| Gemini | DIIS ErrorCode | 处理 |
|---|---|---|
| authentication / permission_denied，1008 鉴权类 | AUTH / PERMISSION_DENIED | 不重试 |
| invalid_request / failed_precondition，1007 | INVALID_ARGUMENT | 不原样重试 |
| rate_limit_exceeded / too_many_requests | RATE_LIMITED | 抖动退避 |
| quota_exceeded / payment_required | RATE_LIMITED（retryable=false） | 直接降级 |
| service_unavailable / api_error，1011，1006 | UNAVAILABLE | 退避重连，带最新 handle |
| deadline_exceeded | TIMEOUT | 重连 |
| 1008 且 reason 为无活动超时 | TIMEOUT | 按需重连，不计入熔断 |

close code 不足以单独定性，须同时检查 reason。

## 事件映射

| Gemini（Bidi / Interactions） | DIIS RealtimeEvent | 本地动作 |
|---|---|---|
| serverContent.modelTurn inlineData / output.audio.append | audio | 经 Playback staging |
| inputTranscription / transcript source=user | input_transcript | 更新 Context |
| outputTranscription / transcript source=model | output_transcript | 标记为未对齐文本 |
| serverContent.interrupted / output.interrupted | interrupted | 停止接收该 response；stop 由 PlaybackController 执行并回执 |
| toolCall / function_call | tool_call | 经 Agent Gateway 权限检查 |
| toolCallCancellation / — | tool_call_cancelled | 取消只读工具；已产生副作用的任务不假装撤销 |
| turnComplete（非 ET）/ status idle | turn_idle | 关闭 Turn |
| goAway / interaction.requires_reconnection | going_away | 进入 DRAINING |
| sessionResumptionUpdate / — | resume_handle | 仅内存保存 |
| usageMetadata / usage_update | usage | 计费观测 |

`generationComplete` 只表示生成完成，不表示播放完成。

## 连接、断线、恢复

```mermaid
sequenceDiagram
  participant D as DIIS
  participant G as Gemini
  D->>G: connect + setup(转录、resumption、压缩、工具)
  D->>G: 16 kHz PCM 持续发送
  G-->>D: 音频/转录/工具
  G-->>D: GoAway
  D->>D: 结算当前播放事务
  D->>G: 新连接 + handle
  alt 恢复成功
    G-->>D: 继续（epoch 不变，connection_id 更新）
  else 失败
    D->>D: epoch+1；新会话注入摘要，或降级 Route A
  end
```

## 交付结算与防重复回答

- 以 response_id + chunk_index 去重；重连后 Interactions 不会重发 output.audio.start，Adapter 不得依赖它。
- 服务端历史按“已发送”保留（G-04），而用户只听到了更少。DIIS Ledger 为权威：发生截断时在下一轮注入“用户仅听到……”的修正说明，若不可行则重建会话。
- 恢复后若服务端重放同一回答，按内容指纹与 response_id 抑制播放。
- 降级 Route A 时，只把 HEARD 内容当作已回答；UNCERTAIN 带标记交给 LLM，不自动复述整段。

## Context 不可迁移时

resume handle 或服务端状态无法交给其他 Provider。以 DIIS 文本 Context（超限时摘要）种子化新会话（Interactions 的 silent 输入，或 Bidi 的 send_client_content 且 turn_complete=false）。音色、情绪与服务端思考状态丢失须记录。

## 安全与隐私

默认关闭；启用须同时满足 `privacy.allow_cloud_audio=true` 与付费层确认（建议）。API Key 仅从密钥存储读取，日志屏蔽 `key=`、`access_token`、`auth_token` 查询参数。

## 计费控制

设每日分钟与 token 上限；超限即降级或停止。长静默时不靠发送静音保活：停发音频并发 audioStreamEnd，接近 120 秒（G-20）时主动关闭，保存 resume handle，下次起声按需重连，起声音频用本地预滚缓冲补发。重连时延须在 P9 实测（OQ-13）。

## P9 实测清单

连接、GoAway 恢复、resume 失败、打断时序、中文转录质量、工具取消、计费对账、地区与网络。对应 [TEST-LIVE-*](11-ACCEPTANCE-TEST-SPECIFICATION.md)。
