# P8 Coding Agent Prompt：Conversation Orchestrator

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P8 Plan](../lifecycle/P8/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P8/01-INPUT-AND-DEPENDENCIES.md)、[P7 Handoff](../lifecycle/P7/06-NEXT-PHASE-HANDOFF.md)。

## 目标

完整级联对话。

## 前置检查

依赖：P7。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. Turn Lifecycle
2. Context 管理与摘要
3. 取消级联与错误处理
4. 接入一个真实 LLMProvider（ADR-009）

## 交付物

- Turn Lifecycle
- Context Management
- Cancellation
- Error Handling
- LLM Adapter
- Conversation Integration Report

## 验收

- TEST-CON-006、TEST-CON-009 与端到端级联用例 PASS
测试：TEST-CON-009。

## 结束动作

填写 lifecycle/P8/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
