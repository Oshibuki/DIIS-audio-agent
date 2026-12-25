# P12 Coding Agent Prompt：性能和稳定性

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P12 Plan](../lifecycle/P12/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P12/01-INPUT-AND-DEPENDENCIES.md)、[P11 Handoff](../lifecycle/P11/06-NEXT-PHASE-HANDOFF.md)。

## 目标

验证资源与稳定性。

## 前置检查

依赖：P11。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. RSS/PSS 与 CPU
2. 延迟
3. 压力与 30/60 分钟 Soak
4. 故障恢复

## 交付物

- RSS/PSS 报告
- CPU 报告
- Latency Report
- Stress Test
- Soak Test
- 故障恢复报告

## 验收

- TEST-RES-001..007 PASS
测试：TEST-RES-001, TEST-RES-002, TEST-RES-003, TEST-RES-004, TEST-RES-005, TEST-RES-006, TEST-RES-007。

## 结束动作

填写 lifecycle/P12/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
