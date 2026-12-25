# P6 Coding Agent Prompt：AEC 与 Barge-in

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [特别约束](#特别约束) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P6 Plan](../lifecycle/P6/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P6/01-INPUT-AND-DEPENDENCIES.md)、[P5 Handoff](../lifecycle/P5/06-NEXT-PHASE-HANDOFF.md)。

## 目标

保护性插话。

## 前置检查

依赖：P4, P5。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. AEC Engine 选型 POC
2. Playback Reference
3. 门控与状态机
4. 最小 stop/前沿回执
5. 误触发与延迟测试

## 交付物

- AEC Engine
- Playback Reference
- Protected Barge-in
- 状态机
- 延迟测试
- 误触发测试

## 特别约束

加载 echo-cancel 模块或改系统音频配置须先获批准；AEC 选型按 OQ-07 做对比。

## 验收

- TEST-BRG-001..010 PASS；五项指标有实测值
测试：TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010。

## 结束动作

填写 lifecycle/P6/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
