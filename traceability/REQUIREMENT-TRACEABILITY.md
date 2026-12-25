# 需求追踪矩阵

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[矩阵](#矩阵)

本表是需求清单的权威来源。Implementation 与 Evidence 在实现前为 TBD。

## 矩阵

| Requirement | 描述 | Module | Interface | Implementation | Test | Evidence | Status |
|---|---|---|---|---|---|---|---|
| REQ-ASR-001 | ASR 可独立替换，支持流式/partial/final/时间戳/语言/取消/Reset/重连 | ASR Registry | ASRProvider | TBD | TEST-ASR-001..009, TEST-SW-001 | TBD | PLANNED |
| REQ-TTS-001 | TTS 可独立替换，支持流式/音色/语速/revision/取消 | TTS Registry | TTSProvider | TBD | TEST-TTS-001..007, TEST-SW-002 | TBD | PLANNED |
| REQ-LLM-001 | LLM 可独立替换，流式/工具/取消/超时/用量 | LLM Registry | LLMProvider | TBD | TEST-CON-001, TEST-SW-003 | TBD | PLANNED |
| REQ-LIVE-001 | Realtime 可独立替换且支持 Gemini Live | Realtime Registry | RealtimeSpeechProvider | TBD | TEST-LIVE-001..009, TEST-SW-004 | TBD | PLANNED |
| REQ-PIPE-001 | 支持 ASR→LLM→TTS 流水线 | Conversation Orchestrator | ConversationOrchestrator | TBD | TEST-CON-009 | TBD | PLANNED |
| REQ-DEP-001 | 支持本地、云端与混合部署 | Configuration Manager | ProviderCapabilities | TBD | TEST-CON-008, TEST-SEC-002 | TBD | PLANNED |
| REQ-AUD-001 | 播放期间持续采集，时间轴统一 | Audio Runtime | AudioSource | TBD | TEST-AUD-001..006 | TBD | PLANNED |
| REQ-BRG-001 | 可验证的用户插话且 AEC 保护 | AEC Engine | TurnDecisionProvider | TBD | TEST-BRG-001..010 | TBD | PLANNED |
| REQ-PLY-001 | AEC 参考与播放事务 | Playback Controller | PlaybackController | TBD | TEST-BRG-007, TEST-BRG-008, TEST-TTS-004 | TBD | PLANNED |
| REQ-DLV-001 | TTS 交付状态追踪 | Delivery Ledger | DeliveryLedger | TBD | TEST-DLV-001..006 | TBD | PLANNED |
| REQ-AGT-001 | 后台 Claude Code、Codex 等 Agent | Agent Gateway | AgentBackendPort | TBD | TEST-AGT-001..009 | TBD | PLANNED |
| REQ-SW-001 | 切换、故障恢复和降级 | Switching Manager | ProviderSwitchingManager | TBD | TEST-SW-001..008 | TBD | PLANNED |
| REQ-ZH-001 | 中文优先实时交互 | ASR/TTS Adapter | ASRProvider, TTSProvider | TBD | TEST-ASR-001..004, TEST-TTS-001 | TBD | PLANNED |
| REQ-RES-001 | 资源可测量可控制 | Resource Guard | ResourceMonitor | TBD | TEST-RES-001..007 | TBD | PLANNED |
| REQ-CON-001 | 统一事件协议与契约 | Event Bus | EventEnvelope | TBD | TEST-CON-001..008 | TBD | PLANNED |
| REQ-SEC-001 | 安全与隐私基线 | Configuration Manager | AgentPermissionPolicy | TBD | TEST-SEC-001..004 | TBD | PLANNED |
