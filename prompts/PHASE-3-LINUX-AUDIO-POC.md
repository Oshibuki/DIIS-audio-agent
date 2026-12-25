# P3 Coding Agent Prompt：Linux Audio POC

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [特别约束](#特别约束) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P3 Plan](../lifecycle/P3/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P3/01-INPUT-AND-DEPENDENCIES.md)、[P2 Handoff](../lifecycle/P2/06-NEXT-PHASE-HANDOFF.md)。

## 目标

稳定采集与播放。

## 前置检查

依赖：P2。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. PipeWire Adapter
2. 连续采集与播放
3. Audio Clock 与 Sample Cursor
4. 热插拔

## 交付物

- PipeWire Adapter
- Capture
- Playback
- Audio Clock
- Hotplug
- Audio POC Report

## 特别约束

使用独立的 PipeWire 流；不得修改系统 PipeWire 配置。

## 验收

- TEST-AUD-001..006 PASS
测试：TEST-AUD-001, TEST-AUD-002, TEST-AUD-003, TEST-AUD-004, TEST-AUD-005, TEST-AUD-006。

## 结束动作

填写 lifecycle/P3/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
