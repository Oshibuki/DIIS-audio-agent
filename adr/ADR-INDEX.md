# ADR 索引

> 文档版本 0.3.1 ｜ 状态：Draft ｜ 更新：2026-12-27 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[列表](#列表)

状态取值：Proposed、Accepted、Rejected、Superseded。模板见 [ADR-TEMPLATE](../templates/ADR-TEMPLATE.md)。

## 列表

| ADR | 状态 |
|---|---|
| [ADR-001 Provider 中立](ADR-001-PROVIDER-NEUTRAL-ARCHITECTURE.md) | Accepted |
| [ADR-002 双轨语音](ADR-002-DUAL-SPEECH-ROUTE.md) | Accepted |
| [ADR-003 时间轴与身份](ADR-003-AUDIO-TIMEBASE-AND-EVENT-IDENTITY.md) | Accepted |
| [ADR-004 AEC 保护插话](ADR-004-AEC-PROTECTED-BARGE-IN.md) | Accepted（规则）/ 选型 Proposed（非阻塞延期，P6 终裁） |
| [ADR-005 交付账本](ADR-005-PLAYBACK-DELIVERY-LEDGER.md) | Accepted |
| [ADR-006 资源预算](ADR-006-RESOURCE-BUDGET.md) | Accepted |
| [ADR-007 Gemini 接入](ADR-007-GEMINI-TRANSPORT.md) | Proposed（P1 裁决延期 P9 入口终裁，非 P1 阻塞项） |
| [ADR-008 进程与 IPC](ADR-008-PROCESS-AND-IPC.md) | Accepted |
| [ADR-009 路线图缺口](ADR-009-ROADMAP-GAPS.md) | Accepted |
| [ADR-010 目标平台、本地优先与非商业研究范围](ADR-010-TARGET-PLATFORM-AND-LOCAL-FIRST.md) | Accepted |
| [ADR-011 audio-worker 语言与 Chotu 外部适配边界](ADR-011-AUDIO-WORKER-LANGUAGE-AND-CHOTU-BOUNDARY.md) | Accepted |
| [ADR-012 阶段门禁的并行规则](ADR-012-PHASE-GATE-PARALLELISM.md) | Accepted |
| [ADR-013 非语音显式停止与审批交互入口](ADR-013-LOCAL-CONTROL-AND-APPROVAL-UI.md) | Accepted |
| [ADR-014 LLM 接入本地 Magpie 网关代理与隐私标签](ADR-014-MAGPIE-LLM-GATEWAY-AND-PRIVACY.md) | Accepted |
| [ADR-015 修订 TEST-SEC-002 隐私验收口径](ADR-015-SEC-002-PRIVACY-CRITERIA.md) | Accepted |
| [ADR-016 Agent Gateway 采用通用 ACP 协议与可移植配置 Profile](ADR-016-AGENT-GATEWAY-ACP-PROFILES.md) | Accepted |
| [ADR-017 修订 TEST-AUD-004 热插拔验收口径](ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) | Accepted（P1 审查采纳，自 P1 门禁签字生效） |
| [ADR-018 PipeWire 后端绑定与热插拔设计](ADR-018-PIPEWIRE-BACKEND-BINDING-AND-HOTPLUG-DESIGN.md) | Accepted（P3 设计评审确认） |
| [ADR-019 ASR 独立服务进程、数据面契约与重采样归属](ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md) | Accepted（P4 入口设计评审确认） |
| [ADR-020 TTS 服务进程、段修订窗口与播放消费边界](ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md) | Accepted（P5 设计裁决质询确认，2026-12-26） |
| [ADR-021 AEC 引擎路线（进程内 WebRTC APM vs PipeWire echo-cancel）](ADR-021-AEC-ENGINE-ROUTE.md) | Accepted（2026-12-26 POC 数据后终裁，DEC-P6-003；路线 B 保留 POC-only，OQ-07 待门禁签字后关闭） |

补充约定：新 ADR 沿用本仓库 `adr/ADR-NNN-<UPPER-KEBAB>.md` 与十节正文模板（`finalize.py` 补版本头与目录），不另建 `docs/adr/0001-slug.md` 目录。领域术语见根目录 [GLOSSARY.md](../GLOSSARY.md)。
