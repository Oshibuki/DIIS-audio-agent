# P6 AEC 与 Barge-in — Phase Plan

> 文档版本 0.4.0 ｜ 状态：In Progress ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [目标](#目标) · [任务](#任务) · [交付物](#交付物) · [风险](#风险) · [本阶段文档](#本阶段文档)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | AI 代理（调度者；实施走子代理流水线） |
| 关联 Issue | 规格 spec #69；阶段追踪 #7；实施工单 #70–#80（P6-V1..P6-V11，均为 #69 的 GitHub 子 issue 并带原生 blocked-by 边）。集成分支 `p6/aec-bargein`（基点 `ce1b0a4`）。 |
| 关联任务 | P6.1（AEC Engine 选型 POC → #72→#73）；P6.2（Playback Reference → #71）；P6.3（门控与状态机 → #70→#76）；P6.4（最小 stop/前沿回执 → #74→#75）；P6.5（误触发与延迟测试 → #77→#78→#79）；收尾 #80 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | N/A |

## 目标

保护性插话

## 任务

- [ ] AEC Engine 选型 POC（#72 路线 A → #73 路线 B POC 对照裁决）
- [ ] Playback Reference（#71）
- [ ] 门控与状态机（#70 决策核心 → #76 采集侧/状态机集成）
- [ ] 最小 stop/前沿回执（#74 截流 → #75 StopReceipt/控制台）
- [ ] 误触发与延迟测试（#77 harness + 003/007/008 → #78 语料计划 → #79 实录 + 001/002/009/010）
- [ ] 收尾（#80 全量回归/报告/送签）

## 交付物

- [ ] AEC Engine
- [ ] Playback Reference
- [ ] Protected Barge-in
- [ ] 状态机
- [ ] 延迟测试
- [ ] 误触发测试

## 风险

回声残留；系统配置改动需批准

## 本阶段文档

AEC 设计、Barge-in 测试规范、误触发和延迟报告
