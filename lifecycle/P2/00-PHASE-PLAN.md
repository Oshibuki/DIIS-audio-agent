# P2 Contract 与 Mock — Phase Plan

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [目标](#目标) · [任务](#任务) · [交付物](#交付物) · [风险](#风险) · [本阶段文档](#本阶段文档)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P2 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P2 Contract 与 Mock 实施执行者） |
| 关联任务 | P2.1; P2.2; P2.3; P2.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-CON-001, TEST-CON-002, TEST-CON-003, TEST-CON-004, TEST-CON-005, TEST-CON-006, TEST-CON-007, TEST-CON-008 |
| 相关 Commit | P1 签字 commit `abf98f5`；P2 签字后本地完成 commit（hash 记录于 Issue #3 关闭评论，已 push 至 origin/main） |

## 目标

用 Mock 固化契约

## 任务

- [x] 实现类型与 Schema（复用 P1 冻结契约，实现 `src/core/` 事件信封/状态机/fencing/幂等、`src/ipc/` 帧与握手、`src/config/` 路径解析与配置校验）
- [x] 实现五类 Mock（`src/testing/mocks/` 正式 Mock ASR/TTS/LLM/Realtime/Agent + 统一 `FaultInjectionConfig`；`examples/mock-*.ts`、`examples/*-example.ts` 改为轻量 re-export）
- [x] 实现状态机与事件信封（11 张状态机表 + Barge-in 强制规则 = 12 类内核；`protocol_version="0.3"`、`schema_revision=1` 控制握手）
- [x] 编写契约测试（`tests/contract/` 24 个 `node:test` 用例；`tests/fixtures/` FX-SINE/FX-EVT 合成夹具）

## 交付物

- [x] TypeScript Interfaces（冻结契约 + `src/core/` 内核实现）
- [x] JSON Schema（5 个冻结，零新增）
- [x] Mock ASR/TTS/LLM/Realtime/Agent（五类正式 Mock + 故障注入）
- [x] Contract Tests（24/24 PASS）
- [x] Schema Validation Report（EV-CON-005、EV-CON-012）

## 风险

Mock 过于理想化（由统一 `FaultInjectionConfig` 十类故障注入缓解；真实 Provider 行为仍待 P4–P11 契约套件复测）

## 本阶段文档

接口实现报告、Schema 验证、Mock 报告、契约测试（详见 `02`、`03`、`04` 与 `evidence/contracts/EV-CON-004..012`）。
