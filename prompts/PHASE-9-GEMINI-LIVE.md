# P9 Coding Agent Prompt：Gemini Live Adapter

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [特别约束](#特别约束) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P9 Plan](../lifecycle/P9/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P9/01-INPUT-AND-DEPENDENCIES.md)、[P8 Handoff](../lifecycle/P8/06-NEXT-PHASE-HANDOFF.md)。

## 目标

可选 Realtime 路线。

## 前置检查

依赖：P8。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. 重新核对官方资料
2. Adapter 与双向音频
3. 打断与工具映射
4. 恢复与降级

## 交付物

- 官方 API 研究
- Adapter
- 双向音频
- 打断映射
- Tool Calling
- Session Recovery
- Gemini POC Report

## 特别约束

开始前重新核对 docs/07 的每一条来源（模型与接口变化快）。真实调用前须获得上传音频与费用授权；否则标 BLOCKED。

## 验收

- TEST-LIVE-001..009 PASS 或如实 BLOCKED
测试：TEST-LIVE-001, TEST-LIVE-002, TEST-LIVE-003, TEST-LIVE-004, TEST-LIVE-005, TEST-LIVE-006, TEST-LIVE-007, TEST-LIVE-008, TEST-LIVE-009。

## 结束动作

填写 lifecycle/P9/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
