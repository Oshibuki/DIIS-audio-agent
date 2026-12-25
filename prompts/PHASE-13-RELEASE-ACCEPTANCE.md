# P13 Coding Agent Prompt：发布验收

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P13 Plan](../lifecycle/P13/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P13/01-INPUT-AND-DEPENDENCIES.md)、[P12 Handoff](../lifecycle/P12/06-NEXT-PHASE-HANDOFF.md)。

## 目标

完整验收与发布。

## 前置检查

依赖：P12。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. 完整系统测试
2. 编写部署、运维、用户手册
3. Known Issues 与 Release Notes
4. 最终验收

## 交付物

- 完整系统测试
- 部署手册
- 运维手册
- 用户手册
- Known Issues
- Release Notes
- 最终验收报告

## 验收

- 所有发布阻断用例 PASS
- 需求矩阵无空 Evidence
测试：全量回归（全部 TEST-*）。

## 结束动作

填写 lifecycle/P13/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
