# Roadmap 与 WBS

> 文档版本 0.6.0 ｜ 状态：Draft ｜ 更新：2026-12-27 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[总览](#总览) · [P0 项目基线与只读调查](#p0-项目基线与只读调查) · [P1 架构和接口冻结](#p1-架构和接口冻结) · [P2 Contract 与 Mock](#p2-contract-与-mock) · [P3 Linux Audio POC](#p3-linux-audio-poc) · [P4 ASR Provider](#p4-asr-provider) · [P5 TTS Provider](#p5-tts-provider) · [P6 AEC 与 Barge-in](#p6-aec-与-barge-in) · [P7 Playback 与 Delivery](#p7-playback-与-delivery) · [P8 Conversation Orchestrator](#p8-conversation-orchestrator) · [P9 Gemini Live Adapter](#p9-gemini-live-adapter) · [P10 Provider Switching](#p10-provider-switching) · [P11 Agent Gateway](#p11-agent-gateway) · [P12 性能和稳定性](#p12-性能和稳定性) · [P13 发布验收](#p13-发布验收)

阶段按下方依赖表实施门禁，验收逐阶段进行（含 Documentation Gate 与人工签字）；前置未通过不得开始依赖它的实现（例外须书面批准并记入偏差）。按 ADR-012，`P4` 与 `P5` 在 `P3` 验收后可并行推进，无其他相互依赖的阶段亦可并行。当前阶段状态见下方规范行与状态表（各状态镜像文件须逐字同步，见 [docs/15 阶段状态同步](15-DOCUMENT-LIFECYCLE-MANAGEMENT.md)）。生成脚本已归档至 `scripts/bootstrap/generate.py` 并加防误跑保护，本文直接维护。

> 当前阶段状态：P0、P1、P2、P3、P4、P5、P6 已通过；P7–P13 未开始。

设计评审后的整体开发路线、并行计划与行动清单见 [《DIIS 0.3 开发路线与行动纲要》](16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md)。

## 总览

```mermaid
flowchart LR
  P0 --> P1 --> P2 --> P3
  P3 --> P4 --> P6
  P3 --> P5 --> P6
  P6 --> P7 --> P8 --> P9 --> P10 --> P11 --> P12 --> P13
```

| 阶段 | 名称 | 依赖 | 状态 |
|---|---|---|---|
| P0 | 项目基线与只读调查 | 无 | 已通过 |
| P1 | 架构和接口冻结 | P0 | 已通过 |
| P2 | Contract 与 Mock | P1 | 已通过 |
| P3 | Linux Audio POC | P2 | 已通过 |
| P4 | ASR Provider | P3 | 已通过（2026-12-26 人工签字；`TEST-ASR-001..009` 全 PASS，E3+E4） |
| P5 | TTS Provider | P3 | 已通过（13 切片完成、全量回归全 PASS、两轴评审修复闭合；2026-12-26 人工签字独立门禁，签字记录见 [lifecycle/P5/05](../lifecycle/P5/05-PHASE-ACCEPTANCE.md)；`p5/tts-provider` 已推送，合并 `main` 走 PR） |
| P6 | AEC 与 Barge-in | P4, P5 | 已通过（2026-12-27 人工签字独立门禁，APPROVED；E3 `TEST-BRG-004/005/006` PASS、E4 设备项按 DEC-P6-013 保持 BLOCKED/PLANNED 并以 E3 仿真补充证据披露；签字记录见 [lifecycle/P6/05](../lifecycle/P6/05-PHASE-ACCEPTANCE.md)；`p6/aec-bargein` 已推送，合并 `main` 走 PR） |
| P7 | Playback 与 Delivery | P6 | 未开始 |
| P8 | Conversation Orchestrator | P7 | 未开始 |
| P9 | Gemini Live Adapter | P8 | 未开始 |
| P10 | Provider Switching | P9（P9 若 BLOCKED 须经批准以 Mock 进行并记录偏差） | 未开始 |
| P11 | Agent Gateway | P10 | 未开始 |
| P12 | 性能和稳定性 | P11 | 未开始 |
| P13 | 发布验收 | P12 | 未开始 |

## P0 项目基线与只读调查

| 项 | 内容 |
|---|---|
| Goal | 确认实际环境和工程条件，不修改任何现有项目 |
| Inputs | 本文档包；目标机器与仓库的只读访问 |
| Dependencies | 无 |
| Tasks (WBS) | P0.1 调查 OS、Kernel、PipeWire、音频设备；P0.2 调查 CPU、RAM、GPU、网络；P0.3 审计现有仓库（含 Chotu，只读）；P0.4 盘点依赖与许可证、可用模型和服务 |
| Deliverables | 环境调查报告；源码调查报告；依赖与许可证报告；硬件能力报告；风险登记表；项目基线 |
| Risks | 无仓库访问权；环境与假设不符 |
| Acceptance Criteria | 六份报告齐全且每条结论有证据；仓库 git status 调查前后一致；OQ-01、OQ-02 已回答或标 BLOCKED |
| Automated Tests | 报告字段检查 |
| Device Tests | 记录 wpctl/pw-dump 等只读输出 |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |
| Handoff | [P0 Handoff](../lifecycle/P0/06-NEXT-PHASE-HANDOFF.md) |

## P1 架构和接口冻结

| 项 | 内容 |
|---|---|
| Goal | 完成架构审查并冻结 0.3 |
| Inputs | P0 基线；docs/01-09 |
| Dependencies | P0 |
| Tasks (WBS) | P1.1 审查 PRD、架构、接口、状态机、事件协议；P1.2 裁决所有 Proposed ADR；P1.3 确定语言与仓库布局；P1.4 制定兼容性策略 |
| Deliverables | PRD；System Architecture；DIIS 0.3 Interface；State Machines；Event Protocol；ADR；Compatibility Policy |
| Risks | 假设被 P0 推翻 |
| Acceptance Criteria | 审查记录有签字人；无未裁决的阻塞性 ADR |
| Automated Tests | tsc 与 Schema 校验 |
| Device Tests | 不适用 |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |
| Handoff | [P1 Handoff](../lifecycle/P1/06-NEXT-PHASE-HANDOFF.md) |

## P2 Contract 与 Mock

| 项 | 内容 |
|---|---|
| Goal | 用 Mock 固化契约 |
| Inputs | 冻结接口 |
| Dependencies | P1 |
| Tasks (WBS) | P2.1 实现类型与 Schema；P2.2 实现五类 Mock；P2.3 实现状态机与事件信封；P2.4 编写契约测试 |
| Deliverables | TypeScript Interfaces；JSON Schema；Mock ASR/TTS/LLM/Realtime/Agent；Contract Tests；Schema Validation Report |
| Risks | Mock 过于理想化 |
| Acceptance Criteria | TEST-CON-001..008 全部 PASS；Mock 支持故障注入 |
| Automated Tests | 单元与契约测试 |
| Device Tests | 不适用 |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |
| Handoff | [P2 Handoff](../lifecycle/P2/06-NEXT-PHASE-HANDOFF.md) |

## P3 Linux Audio POC

| 项 | 内容 |
|---|---|
| Goal | 稳定采集与播放 |
| Inputs | P0 硬件报告 |
| Dependencies | P2 |
| Tasks (WBS) | P3.1 PipeWire Adapter；P3.2 连续采集与播放；P3.3 Audio Clock 与 Sample Cursor；P3.4 热插拔 |
| Deliverables | PipeWire Adapter；Capture；Playback；Audio Clock；Hotplug；Audio POC Report |
| Risks | 设备时钟漂移；权限 |
| Acceptance Criteria | TEST-AUD-001..006 PASS（其中 TEST-AUD-004 按 ADR-017 Profile V 替代口径验收并注明 Profile U 物理 USB 未覆盖） |
| Automated Tests | C++ ctest 7/7（core/ipc/shared_ring/clock/aud/source/playback）+ Node 单测 10/10 + `validate.py` TOTAL_FAIL 0 |
| Device Tests | 30 分钟采集（EV-AUD-001/002，1805 s / 180503 帧，xrun=0）与热插拔（EV-AUD-004/005，按 ADR-017 Profile V 虚拟节点 10 循环断连重建，10/10 恢复、最大 0.0223 s；Profile U 物理 USB 未覆盖，RK-18 Open） |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过（2026-12-25 人工签字通过） |
| Handoff | [P3 Handoff](../lifecycle/P3/06-NEXT-PHASE-HANDOFF.md) |

## P4 ASR Provider

| 项 | 内容 |
|---|---|
| Goal | 中文流式识别可替换 |
| Inputs | 中文测试集（[docs/19](19-CHINESE-ASR-TEST-SPEC.md) 口径：`zh-base` CV clean 200、`zh-num`/`zh-mix` LtVox 合成各 50、`zh-proper` Genshin 真人 50） |
| Dependencies | P3 |
| Tasks (WBS) | P4.1 ASR Adapter；P4.2 Registry；P4.3 至少一个本地候选与 Mock 对照；P4.4 CER 与延迟测量 |
| Deliverables | ASR Adapter；中文流式识别；Provider Registry；ASR Test Report；准确率和延迟报告 |
| Risks | 模型下载需批准；资源不足；`zh-num`/`zh-mix` 仅合成来源（RK-11）；sherpa 头文件与 ORT 混链（RK-14） |
| Acceptance Criteria | TEST-ASR-001..009 PASS；CER 如实记录（真人与合成分表） |
| Automated Tests | 沙箱 E3：`diis-asr-service` 会话层单测 26/26（ON）/25/25（OFF）、TS 契约 53 pass / 3 skipped、`npm run check` TOTAL_FAIL 0（`TEST-ASR-005..008`，EV-ASR-005..008） |
| Device Tests | 目标机 E4：sherpa 构建自检（EV-ASR-002）、真引擎接入自测（EV-ASR-010）、四子集 350 条实测（EV-ASR-011..019：`TEST-ASR-001/002/003/004/009` PASS，CER `zh-base` 0.21017 / `zh-num` 0.13035 / `zh-mix` 0.33671 / `zh-proper` 0.33937）、第二候选 Paraformer 非流式同集对比（EV-ASR-020，非 TEST ID） |
| Exit Criteria | 验收条件全部满足（`TEST-ASR-001..009` 全 PASS、CER 如实记录）且 Documentation Gate 十三项通过（2026-12-26 人工签字通过，[lifecycle/P4/05](../lifecycle/P4/05-PHASE-ACCEPTANCE.md)） |
| Handoff | [P4 Handoff](../lifecycle/P4/06-NEXT-PHASE-HANDOFF.md)（已随签字生效） |

## P5 TTS Provider

| 项 | 内容 |
|---|---|
| Goal | 流式合成可替换 |
| Inputs | P0 对 Chotu 的审计；上游 LtVox `811d669`（Apache-2.0，固定权重）；P2 冻结 TTS 契约；入口裁决见 [lifecycle/P5/01](../lifecycle/P5/01-INPUT-AND-DEPENDENCIES.md)；spec issue #55 |
| Dependencies | P3 |
| Tasks (WBS) | P5.1 TTS Adapter（`diis-tts-ltvox-service` 独立进程、上游只读引用自有桥接，不改 kit 仓库）；P5.2 流式输出与重采样；P5.3 声线配置（3 固定声线 + style，语速 `rate` 仅 `1.0` 记偏差 DEC-P5-001）；P5.4 音质与首包评估（含第二真实候选 MeloTTS 离线同集对比） |
| Deliverables | TTS Adapter；流式音频输出；声线配置；格式转换；TTS Test Report；TTS Provider 设计与音质评估规范（[docs/20](20-TTS-PROVIDER-DESIGN.md)、[docs/21](21-CHINESE-TTS-QUALITY-SPEC.md)） |
| Risks | 许可证（AISHELL-3 非商业研究限制）；首包过慢；上游非重入（RK-13）；P3 无 PipeWire 输出消费者（由 P5 补齐） |
| Acceptance Criteria | TEST-TTS-001..007 PASS（判据按 DEC-P5-004/DEC-P5-005 收紧，独立门禁签字） |
| Automated Tests | 契约测试（`FakeTtsEngine` + `MockTtsProvider` 共用断言，`DIIS_BUILD_LTVOX_TTS` 默认 OFF；003/005 为 E3） |
| Device Tests | 听测与首包实测（001/002/004/006/007 须目标机 E4；MeloTTS 离线对比与盲听 MOS 按 `docs/21`） |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 十三项通过并经独立人工签字（P6 入口要求 P4 与 P5 均签字通过） |
| Handoff | [P5 Handoff](../lifecycle/P5/06-NEXT-PHASE-HANDOFF.md)（待 P5 验收后生效） |

## P6 AEC 与 Barge-in

| 项 | 内容 |
|---|---|
| Goal | 保护性插话 |
| Inputs | P3 参考路径 |
| Dependencies | P4, P5 |
| Tasks (WBS) | P6.1 AEC Engine 选型 POC；P6.2 Playback Reference；P6.3 门控与状态机；P6.4 最小 stop/前沿回执；P6.5 误触发与延迟测试 |
| Deliverables | AEC Engine；Playback Reference；Protected Barge-in；状态机；延迟测试；误触发测试 |
| Risks | 回声残留；系统配置改动需批准 |
| Acceptance Criteria | TEST-BRG-001..010 PASS；五项指标有实测值 |
| Automated Tests | 门控单测与录音回放 |
| Device Tests | 外放实测与外部回采 |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |
| Handoff | [P6 Handoff](../lifecycle/P6/06-NEXT-PHASE-HANDOFF.md) |

## P7 Playback 与 Delivery

| 项 | 内容 |
|---|---|
| Goal | 交付状态可信 |
| Inputs | P6 stop 路径 |
| Dependencies | P6 |
| Tasks (WBS) | P7.1 Staging Buffer；P7.2 Submitted Frontier；P7.3 Playback Controller；P7.4 Delivery Ledger |
| Deliverables | Staging Buffer；Submitted Frontier；Playback Controller；Delivery Ledger；Heard/Uncertain/Unheard；Delivery Test Report |
| Risks | 设备位置报告不准 |
| Acceptance Criteria | TEST-DLV-001..006 PASS |
| Automated Tests | 属性测试 |
| Device Tests | 回采核对 HEARD 不高估 |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |
| Handoff | [P7 Handoff](../lifecycle/P7/06-NEXT-PHASE-HANDOFF.md) |

## P8 Conversation Orchestrator

| 项 | 内容 |
|---|---|
| Goal | 完整级联对话 |
| Inputs | P4-P7 |
| Dependencies | P7 |
| Tasks (WBS) | P8.1 Turn Lifecycle；P8.2 Context 管理与摘要；P8.3 取消级联与错误处理；P8.4 接入一个真实 LLMProvider（ADR-009） |
| Deliverables | Turn Lifecycle；Context Management；Cancellation；Error Handling；LLM Adapter；Conversation Integration Report |
| Risks | 上下文与交付不一致 |
| Acceptance Criteria | TEST-CON-006、TEST-CON-009 与端到端级联用例 PASS |
| Automated Tests | 集成测试 |
| Device Tests | 中文端到端对话实测 |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |
| Handoff | [P8 Handoff](../lifecycle/P8/06-NEXT-PHASE-HANDOFF.md) |

## P9 Gemini Live Adapter

| 项 | 内容 |
|---|---|
| Goal | 可选 Realtime 路线 |
| Inputs | docs/07；账户与上传授权 |
| Dependencies | P8 |
| Tasks (WBS) | P9.1 重新核对官方资料；P9.2 Adapter 与双向音频；P9.3 打断与工具映射；P9.4 恢复与降级 |
| Deliverables | 官方 API 研究；Adapter；双向音频；打断映射；Tool Calling；Session Recovery；Gemini POC Report |
| Risks | API 变更；地区/费用/隐私 |
| Acceptance Criteria | TEST-LIVE-001..009 PASS 或如实 BLOCKED |
| Automated Tests | 录制帧回放 |
| Device Tests | 经授权的真实 API 实测 |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |
| Handoff | [P9 Handoff](../lifecycle/P9/06-NEXT-PHASE-HANDOFF.md) |

## P10 Provider Switching

| 项 | 内容 |
|---|---|
| Goal | 安全切换与降级 |
| Inputs | 至少两个实现或 Mock |
| Dependencies | P9（P9 若 BLOCKED 须经批准以 Mock 进行并记录偏差） |
| Tasks (WBS) | P10.1 Switching Manager；P10.2 Fallback Policy；P10.3 Rollback；P10.4 Context Migration |
| Deliverables | Switching Manager；Fallback Policy；Rollback；Context Migration；Switching Test Report |
| Risks | 迟到事件污染 |
| Acceptance Criteria | TEST-SW-001..008 PASS |
| Automated Tests | 故障注入 |
| Device Tests | 切换时无双重播放 |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |
| Handoff | [P10 Handoff](../lifecycle/P10/06-NEXT-PHASE-HANDOFF.md) |

## P11 Agent Gateway

| 项 | 内容 |
|---|---|
| Goal | 受控的后台 Agent |
| Inputs | docs/08 |
| Dependencies | P10 |
| Tasks (WBS) | P11.1 Mock Agent；P11.2 通用 ACP AgentBackend（ACP v1 stdio 客户端）；P11.3 预置 Profile 集（Codex `codex-acp`、Claude Code `claude-agent-acp`、CodeBuddy 及扩展模板）；P11.4 权限与非语音审批 |
| Deliverables | Mock Agent；通用 ACP Adapter；预置 Agent Profile 集与配置模板；Permission System；Task Lifecycle；Agent Integration Report |
| Risks | 提示注入；越权 |
| Acceptance Criteria | TEST-AGT-001..009 与 TEST-SEC-001..004 PASS |
| Automated Tests | 沙箱集成测试 |
| Device Tests | 经批准的低风险任务 |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |
| Handoff | [P11 Handoff](../lifecycle/P11/06-NEXT-PHASE-HANDOFF.md) |

## P12 性能和稳定性

| 项 | 内容 |
|---|---|
| Goal | 验证资源与稳定性 |
| Inputs | 完整系统 |
| Dependencies | P11 |
| Tasks (WBS) | P12.1 RSS/PSS 与 CPU；P12.2 延迟；P12.3 压力与 30/60 分钟 Soak；P12.4 故障恢复 |
| Deliverables | RSS/PSS 报告；CPU 报告；Latency Report；Stress Test；Soak Test；故障恢复报告 |
| Risks | 超预算 |
| Acceptance Criteria | TEST-RES-001..007 PASS |
| Automated Tests | 压测脚本 |
| Device Tests | 目标设备 Soak |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |
| Handoff | [P12 Handoff](../lifecycle/P12/06-NEXT-PHASE-HANDOFF.md) |

## P13 发布验收

| 项 | 内容 |
|---|---|
| Goal | 完整验收与发布 |
| Inputs | P0-P12 证据 |
| Dependencies | P12 |
| Tasks (WBS) | P13.1 完整系统测试；P13.2 编写部署、运维、用户手册；P13.3 Known Issues 与 Release Notes；P13.4 最终验收 |
| Deliverables | 完整系统测试；部署手册；运维手册；用户手册；Known Issues；Release Notes；最终验收报告 |
| Risks | 遗留缺陷 |
| Acceptance Criteria | 所有发布阻断用例 PASS；需求矩阵无空 Evidence |
| Automated Tests | 全量回归 |
| Device Tests | 目标设备全量验收 |
| Exit Criteria | 验收条件全部满足且 Documentation Gate 通过 |
| Handoff | [P13 Handoff](../lifecycle/P13/06-NEXT-PHASE-HANDOFF.md) |
