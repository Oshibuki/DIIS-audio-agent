# P1 Coding Agent Prompt：架构和接口冻结

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P1 Plan](../lifecycle/P1/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P1/01-INPUT-AND-DEPENDENCIES.md)、[P0 Handoff](../lifecycle/P0/06-NEXT-PHASE-HANDOFF.md)。

## 目标

完成架构审查并冻结 0.3。

## 前置检查

依赖：P0。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. 审查 PRD、架构、接口、状态机、事件协议
2. 裁决所有 Proposed ADR
3. 确定语言与仓库布局
4. 制定兼容性策略

## 交付物

- PRD
- System Architecture
- DIIS 0.3 Interface
- State Machines
- Event Protocol
- ADR
- Compatibility Policy

## 验收

- 审查记录有签字人
- 无未裁决的阻塞性 ADR
测试：文档审查（无独立 Test ID）。

## 结束动作

填写 lifecycle/P1/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
