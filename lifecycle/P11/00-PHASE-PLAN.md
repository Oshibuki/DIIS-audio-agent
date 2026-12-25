# P11 Agent Gateway — Phase Plan

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [目标](#目标) · [任务](#任务) · [交付物](#交付物) · [风险](#风险) · [本阶段文档](#本阶段文档)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P11 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | 未指派 |
| 关联任务 | P11.1; P11.2; P11.3; P11.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-AGT-001, TEST-AGT-002, TEST-AGT-003, TEST-AGT-004, TEST-AGT-005, TEST-AGT-006, TEST-AGT-007, TEST-AGT-008, TEST-AGT-009, TEST-SEC-001, TEST-SEC-002, TEST-SEC-003, TEST-SEC-004 |
| 相关 Commit | N/A |

## 目标

受控的后台 Agent

## 任务

- [ ] Mock Agent（对应原 P11.1）
- [ ] 通用 ACP AgentBackend（ACP v1 stdio 客户端，对应原 P11.2/P11.3 协议实现）
- [ ] 预置 Profile 集（Codex `codex-acp`、Claude Code `claude-agent-acp`、CodeBuddy 与扩展模板，见 ADR-016）
- [ ] 权限与非语音审批（ADR-013）

## 交付物

- [ ] Mock Agent
- [ ] 通用 ACP Adapter
- [ ] 预置 Agent Profile 集与配置模板
- [ ] Permission System
- [ ] Task Lifecycle
- [ ] Agent Integration Report

## 风险

提示注入；越权

## 本阶段文档

Agent Gateway、权限规范、任务生命周期和安全报告
