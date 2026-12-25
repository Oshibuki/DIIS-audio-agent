# P4 Coding Agent Prompt：ASR Provider

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P4 Plan](../lifecycle/P4/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P4/01-INPUT-AND-DEPENDENCIES.md)、[P3 Handoff](../lifecycle/P3/06-NEXT-PHASE-HANDOFF.md)。

## 目标

中文流式识别可替换。

## 前置检查

依赖：P3。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. ASR Adapter
2. Registry
3. 至少一个本地候选与 Mock 对照
4. CER 与延迟测量

## 交付物

- ASR Adapter
- 中文流式识别
- Provider Registry
- ASR Test Report
- 准确率和延迟报告

## 验收

- TEST-ASR-001..009 PASS；CER 如实记录
测试：TEST-ASR-001, TEST-ASR-002, TEST-ASR-003, TEST-ASR-004, TEST-ASR-005, TEST-ASR-006, TEST-ASR-007, TEST-ASR-008, TEST-ASR-009。

## 结束动作

填写 lifecycle/P4/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
