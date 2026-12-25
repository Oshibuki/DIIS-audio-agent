# P2 Coding Agent Prompt：Contract 与 Mock

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P2 Plan](../lifecycle/P2/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P2/01-INPUT-AND-DEPENDENCIES.md)、[P1 Handoff](../lifecycle/P1/06-NEXT-PHASE-HANDOFF.md)。

## 目标

用 Mock 固化契约。

## 前置检查

依赖：P1。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. 实现类型与 Schema
2. 实现五类 Mock
3. 实现状态机与事件信封
4. 编写契约测试

## 交付物

- TypeScript Interfaces
- JSON Schema
- Mock ASR/TTS/LLM/Realtime/Agent
- Contract Tests
- Schema Validation Report

## 验收

- TEST-CON-001..008 全部 PASS
- Mock 支持故障注入
测试：TEST-CON-001, TEST-CON-002, TEST-CON-003, TEST-CON-004, TEST-CON-005, TEST-CON-006, TEST-CON-007, TEST-CON-008。

## 结束动作

填写 lifecycle/P2/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
