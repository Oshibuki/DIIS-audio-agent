# P6 AEC 与 Barge-in — Phase Plan

> 文档版本 0.5.0 ｜ 状态：Pending Acceptance（实施完成，送签待负责人签字） ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [目标](#目标) · [任务](#任务) · [交付物](#交付物) · [风险](#风险) · [本阶段文档](#本阶段文档) · [状态与完成度](#状态与完成度)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-27 |
| 执行者 | AI 代理（调度者；实施走子代理流水线） |
| 关联 Issue | 规格 spec #69；阶段追踪 #7；实施工单 #70–#80（P6-V1..P6-V11，均为 #69 的 GitHub 子 issue 并带原生 blocked-by 边）。集成分支 `p6/aec-bargein`（基点 `ce1b0a4`；收尾基线 tip `18290af`）。 |
| 关联任务 | P6.1（AEC Engine 选型 POC → #72→#73）；P6.2（Playback Reference → #71）；P6.3（门控与状态机 → #70→#76）；P6.4（最小 stop/前沿回执 → #74→#75）；P6.5（误触发与延迟测试 → #77→#78→#79）；收尾 #80 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | 实施合并链 V1..V10 + 仿真管线/扩展 + 评审修复 A/B/C 至 `18290af`（`p6/aec-bargein`）；#80 收尾本地提交（未 push） |

## 目标

保护性插话

## 任务

- [x] AEC Engine 选型 POC（#72 路线 A → #73 路线 B POC 对照裁决）
- [x] Playback Reference（#71）
- [x] 门控与状态机（#70 决策核心 → #76 采集侧/状态机集成）
- [x] 最小 stop/前沿回执（#74 截流 → #75 StopReceipt/控制台）
- [x] 误触发与延迟测试（#77 harness + 003/007/008 → #78 语料计划 → #79 实录 + 001/002/009/010；设备 E4 未实测，负责人裁决 DEC-P6-013 软件仿真 E3 补充，003/007/008 BLOCKED、001/002/009/010 PLANNED / NOT RUN）
- [x] 收尾（#80 全量回归/报告/送签；送签 Pending 待负责人签字）

## 交付物

- [x] AEC Engine
- [x] Playback Reference
- [x] Protected Barge-in
- [x] 状态机
- [x] 延迟测试
- [x] 误触发测试

## 风险

回声残留；系统配置改动需批准

## 本阶段文档

AEC 设计、Barge-in 测试规范、误触发和延迟报告

## 状态与完成度


- **实施完成度**：V1–V10（含 Phase A）+ 软件仿真管线（DEC-P6-013）与扩展（DEC-P6-014）+ 两轴评审修复 A/B/C 已全部合入 `p6/aec-bargein`（基线 tip `18290af`）。全量回归与收口材料见 [03-TEST-REPORT.md](03-TEST-REPORT.md) / [04-DEVIATIONS-AND-DECISIONS.md](04-DEVIATIONS-AND-DECISIONS.md)。
- **测试结果**：E3 `TEST-BRG-004/005/006` **PASS**（EV-BRG-004/005/006）；E4 设备项 `TEST-BRG-003/007/008` 保持 **BLOCKED**、`TEST-BRG-001/002/009/010` 保持 **PLANNED / NOT RUN**（负责人 2026-12-27 裁决 DEC-P6-013「不便实录，改软件仿真」；E3 仿真补充证据 EV-BRG-SIM-001/002，不改变设备项状态 token、不冒充 E4）。
- **阶段状态**：**Pending Acceptance（送签待负责人签字）**——未自批 APPROVED；状态镜像四文件（README/docs/14/AGENTS.md/docs/10）的「当前阶段状态」行保持「P0–P5 已通过；P6–P13 未开始」口径，待签字后再同步完成态。送签材料见 [05-PHASE-ACCEPTANCE.md](05-PHASE-ACCEPTANCE.md)，P7 交接见 [06-NEXT-PHASE-HANDOFF.md](06-NEXT-PHASE-HANDOFF.md)。
