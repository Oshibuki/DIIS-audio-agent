# P11 Coding Agent Prompt：Agent Gateway

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[使用方式](#使用方式) · [必读](#必读) · [目标](#目标) · [前置检查](#前置检查) · [任务（按序，一次一个验收目标）](#任务按序一次一个验收目标) · [交付物](#交付物) · [特别约束](#特别约束) · [验收](#验收) · [结束动作](#结束动作)

## 使用方式

先遵守 [Master Prompt](MASTER-CODING-AGENT-PROMPT.md)，再执行本文。

## 必读

[Roadmap](../docs/10-ROADMAP-AND-WBS.md)、[P11 Plan](../lifecycle/P11/00-PHASE-PLAN.md)、[输入与依赖](../lifecycle/P11/01-INPUT-AND-DEPENDENCIES.md)、[P10 Handoff](../lifecycle/P10/06-NEXT-PHASE-HANDOFF.md)。

## 目标

受控的后台 Agent。

## 前置检查

依赖：P10。若前置未验收，停止并报告 BLOCKED。

## 任务（按序，一次一个验收目标）

1. Mock Agent（先跑通状态机、幂等与审批流）
2. 通用 ACP AgentBackend（ACP v1 stdio JSON-RPC 客户端，实现 AgentBackendPort）
3. 预置 Agent Profile 集（Codex 经 `codex-acp`、Claude Code 经 `claude-agent-acp`——安装前须向用户报批、CodeBuddy 经 `codebuddy --acp`，以及 OpenCode/Gemini CLI/Qwen/Kimi 配置模板；路径用 ADR-016 的可移植解析规则）
4. 权限与非语音审批（ADR-013；`request_permission` 只回 `allow_once`/`reject_once`）

## 交付物

- Mock Agent
- 通用 ACP Adapter
- 预置 Agent Profile 集与配置模板
- Permission System
- Task Lifecycle
- Agent Integration Report

## 特别约束

真实 Agent 只在一次性工作区执行经批准的低风险任务；禁止 bypassPermissions。

## 验收

- TEST-AGT-001..009 与 TEST-SEC-001..004 PASS
测试：TEST-AGT-001, TEST-AGT-002, TEST-AGT-003, TEST-AGT-004, TEST-AGT-005, TEST-AGT-006, TEST-AGT-007, TEST-AGT-008, TEST-AGT-009, TEST-SEC-001, TEST-SEC-002, TEST-SEC-003, TEST-SEC-004。

## 结束动作

填写 lifecycle/P11/ 下 00–06，登记证据，更新追踪矩阵与 Roadmap，通过 Documentation Gate 后停下，等待人工批准进入下一阶段。
