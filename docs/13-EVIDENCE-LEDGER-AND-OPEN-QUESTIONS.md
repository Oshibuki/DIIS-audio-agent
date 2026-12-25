# Evidence Ledger 与 Open Questions

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[Evidence Ledger](#evidence-ledger) · [Open Questions](#open-questions)

## Evidence Ledger

| Evidence ID | 阶段 | 对应 | 等级 | 内容 | 记录 |
|---|---|---|---|---|---|
| EV-DOC-001 | 文档生成 | Gemini 研究 G-01..21 | E1 | 官方页面查阅 | [来源表](07-GEMINI-LIVE-ADAPTER.md) |
| EV-DOC-002 | 文档生成 | R-01..05 | E1 | 依赖与接口资料 | [研究](02-RESEARCH-AND-ARCHITECTURE-DECISIONS.md) |
| EV-ENV-001 | 文档生成 | 仅沙箱 | E4(沙箱) | 文档生成环境，**非目标设备** | [记录](../evidence/environment/EV-ENV-001.md) |
| EV-CON-001 | 文档生成 | SMOKE-001..010 | E3(Mock) | tsc 与示例冒烟 | [记录](../evidence/contracts/EV-CON-001.md) |
| EV-CON-002 | 文档生成 | 文档与 Schema 校验 | E3 | validate.py 输出 | [记录](../evidence/contracts/EV-CON-002.md) |

## Open Questions

| ID | 问题 | 验证方法 | 阻塞 |
|---|---|---|---|
| OQ-01 | 目标设备 OS/PipeWire/声卡/CPU/RAM/GPU | P0 只读调查 | P3 |
| OQ-02 | Chotu 接口、许可证、流式与取消能力 | P0 只读审计（须授权访问仓库） | P5 |
| OQ-03 | CosyVoice 代码与权重许可证 | 读官方仓库与模型卡 | P5 |
| OQ-04 | resumption handle 有效期：指南写 2 小时，旧发布记录称状态保存最长 24 小时 | 查 API reference 并实测 | P9 |
| OQ-05 | 账户实际配额；错误码实际行为 | 控制台记录与 P9 实测 | P9 |
| OQ-06 | 部署地区是否可用 Gemini | 核对可用地区页与条款 | P9 |
| OQ-07 | 使用 PipeWire echo-cancel 还是进程内 WebRTC APM（前者难以观测收敛状态） | P6 双方案 POC | P6 |
| OQ-08 | 经实测低回声的耳机路径能否作为独立保护策略放开自动插话 | ADR + 误触发实测 | P6 |
| OQ-09 | ACP 是否纳入 AgentBackend | 读规范后出 ADR | P11 |
| OQ-10 | audio-worker 实现语言 | P3 前 ADR | P3 |
| OQ-11 | 各延迟与误触发阈值 | P6/P12 实测后冻结 | P6 |
| OQ-13 | 空闲关闭后按需重连的首响时延是否可接受 | P9 实测并与静音保活费用对比 | P9 |
| OQ-12 | 中文 ASR/TTS 选型 | P4/P5 同集对比 | P4 |

## Open Questions 进展（2026-12-25 设计评审）

- **OQ-01（范围收窄）**：目标设备定为 7840HS / Deepin 25 / PipeWire 1.6.4 本机（[ADR-010](../adr/ADR-010-TARGET-PLATFORM-AND-LOCAL-FIRST.md)）；待 P0 只读采集完整硬件清单并出报告后关闭。USB 声卡热插拔测试硬件待用户提供。
- **OQ-02（预审有结论，待 P0 正式入档）**：只读审计确认本机 Chotu 为 LtVox（非 CosyVoice）x86 C++ 引擎，16 kHz 单声道 12.5 ms 流式回调，支持回调返回非零中止（-15）与进程信号取消；正式接口/许可证报告由 P0 出证据后关闭。
- **OQ-03（已关闭，修正前提）**：本机 Chotu 与 CosyVoice 无关，0.3 不默认依赖 CosyVoice。真实许可证风险为 LtVox 权重训练语料含 AISHELL-3（CC BY-NC-ND 4.0）与 kit 仓库缺 `LICENSE` 文件，按非商业研究范围处理（[ADR-010](../adr/ADR-010-TARGET-PLATFORM-AND-LOCAL-FIRST.md)），P0 许可证报告逐项核验。
- **OQ-10（已关闭）**：`audio-worker` 语言定为 C++20，`voice-runtime` 为 TypeScript/Node 22+（[ADR-011](../adr/ADR-011-AUDIO-WORKER-LANGUAGE-AND-CHOTU-BOUNDARY.md)）。
- **OQ-09（已关闭）**：ACP 纳入 AgentBackend 且作为主力协议——实现通用 ACP v1 stdio Adapter + 可移植 Agent Profile（Codex 走 `codex-acp`、Claude Code 走 `claude-agent-acp`、CodeBuddy 走原生 `codebuddy --acp`，原生 SDK/app-server 客户端降为偏差兜底），详见 [ADR-016](../adr/ADR-016-AGENT-GATEWAY-ACP-PROFILES.md)（2026-12-25，Q19/Q20）。
- **OQ-12（候选信息更新）**：本地 ASR 首选基线已有同机实测依据——sherpa-onnx streaming Zipformer zh int8（Chotu 仓库 ADR-0002 选定，实测 CER clean 13.57% / challenge 32.11%、PSS ~300 MB、RTF ~0.089，构建须避免 CMake 自动拉取静态 ORT 与 GCC 12 ABI 冲突）。P4 在此基础上与至少一个其他候选同集对比。TTS 以 LtVox 为一候选，与另一候选同集对比。
- **OQ-14（已关闭）**：`explicit_stop_only` 与高风险 Agent 审批的非语音确认入口确定为「仅绑定 `127.0.0.1` 且用 0600 token 鉴权的本地 Web 控制台 + 等价本地 CLI」，共用 `playback.explicit_stop` 与 `agent.approval_decision` 内部命令（[ADR-013](../adr/ADR-013-LOCAL-CONTROL-AND-APPROVAL-UI.md)）；P3 先用 CLI 内核，Web 控制台在 P6 前补齐、P11 扩展审批视图。
- **LLM 路线决策（Q11/Q15/Q17，记入 ADR-014）**：弃用 Lemonade 常驻本地 LLM，默认 LLM 走本地回环上的 Magpie 网关（`location: "cloud"`、`needs_network: true`）；`model` 不设代码默认值，须由用户手动配置，缺失拒启。OQ-12 的 TTS 双实现验收口径按 Q18 明确：`TEST-TTS-007` 用两个独立 TTS 实例（或实例 + Mock 故障注入）验证无重叠切换，第二真实引擎选型对比留在 P5 同集评估。
