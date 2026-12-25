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
