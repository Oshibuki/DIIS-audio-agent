# P7 Coding Agent Prompt：Playback 与 Delivery

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P7 Plan](../lifecycle/P7/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P7/01-INPUT-AND-DEPENDENCIES.md)、[P6 Handoff](../lifecycle/P6/06-NEXT-PHASE-HANDOFF.md)。

## 目标

交付状态可信。

## 前置检查

依赖：P6。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. Staging Buffer
2. Submitted Frontier
3. Playback Controller
4. Delivery Ledger

## 交付物

- Staging Buffer
- Submitted Frontier
- Playback Controller
- Delivery Ledger
- Heard/Uncertain/Unheard
- Delivery Test Report

## 验收

- TEST-DLV-001..006 PASS
测试：TEST-DLV-001, TEST-DLV-002, TEST-DLV-003, TEST-DLV-004, TEST-DLV-005, TEST-DLV-006。

## 结束动作

填写 lifecycle/P7/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
