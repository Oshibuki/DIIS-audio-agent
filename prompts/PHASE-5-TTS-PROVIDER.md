# P5 Coding Agent Prompt：TTS Provider

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P5 Plan](../lifecycle/P5/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P5/01-INPUT-AND-DEPENDENCIES.md)、[P4 Handoff](../lifecycle/P4/06-NEXT-PHASE-HANDOFF.md)。

## 目标

流式合成可替换。

## 前置检查

依赖：P3。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. TTS Adapter（Chotu 仅经外部适配，不改其仓库）
2. 流式输出与重采样
3. 音色配置
4. 音质与首包评估

## 交付物

- TTS Adapter
- 流式音频输出
- 音色配置
- 格式转换
- TTS Test Report

## 验收

- TEST-TTS-001..007 PASS
测试：TEST-TTS-001, TEST-TTS-002, TEST-TTS-003, TEST-TTS-004, TEST-TTS-005, TEST-TTS-006, TEST-TTS-007。

## 结束动作

填写 lifecycle/P5/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
