# P10 Coding Agent Prompt：Provider Switching

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P10 Plan](../lifecycle/P10/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P10/01-INPUT-AND-DEPENDENCIES.md)、[P9 Handoff](../lifecycle/P9/06-NEXT-PHASE-HANDOFF.md)。

## 目标

安全切换与降级。

## 前置检查

依赖：P9（P9 若 BLOCKED 须经批准以 Mock 进行并记录偏差）。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. Switching Manager
2. Fallback Policy
3. Rollback
4. Context Migration

## 交付物

- Switching Manager
- Fallback Policy
- Rollback
- Context Migration
- Switching Test Report

## 验收

- TEST-SW-001..008 PASS
测试：TEST-SW-001, TEST-SW-002, TEST-SW-003, TEST-SW-004, TEST-SW-005, TEST-SW-006, TEST-SW-007, TEST-SW-008。

## 结束动作

填写 lifecycle/P10/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
