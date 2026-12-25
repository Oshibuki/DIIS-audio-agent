# Agent Gateway

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[原则](#原则) · [接口与事件](#接口与事件) · [幂等与 epoch](#幂等与-epoch) · [权限模型](#权限模型) · [Claude Code Adapter](#claude-code-adapter) · [Codex Adapter](#codex-adapter) · [ACP](#acp) · [洪峰与背压](#洪峰与背压) · [隔离](#隔离)

## 原则

Agent 生命周期与语音播放完全独立：插话、TTS 取消、Provider 切换都不取消 Agent 任务；取消任务需要显式意图并经确认。

## 接口与事件

AgentBackendPort：Create Task、Activate、Progress、Information、Terminal、Cancel、Timeout、Permission Control、Idempotency。见 [接口](../schemas/diis-v0.3.schema.ts)、[事件 Schema](../schemas/agent-events.schema.json)、[Mock](../examples/mock-agent-provider.ts)。

## 幂等与 epoch

idempotency_key 由 (session_id, turn_id, 规范化指令哈希) 生成；重复创建返回同一任务。旧 epoch 发起的**创建/审批**请求被拒绝；旧任务的终态事件仍记录，但不自动朗读到新会话。

## 权限模型

| 级别 | 默认 | 审批 |
|---|---|---|
| 只读工作区 | 允许 | 否 |
| 写文件 | 拒绝 | 每次 |
| Shell | 拒绝 | 每次 |
| 网络 | 拒绝 | 每次 |
| 删除、推送、支付、发消息 | 拒绝 | 每次，且须屏幕或按键确认 |

语音识别可能出错或被播放声音、旁人语音触发，因此**高风险审批不接受纯语音确认**。

## Claude Code Adapter

依据 R-02（E1）：使用 Agent SDK；permissionMode 用默认或 dontAsk，**禁止 bypassPermissions**；不配置会自动放行 Bash/Write/Edit 的 allow 项；用 hooks 与 deny 规则做硬限制，canUseTool 接审批流；检查项目级 settings.json 的 allow 规则是否会被加载。

## Codex Adapter

依据 R-03（E1）：`codex app-server` 走 stdio；按安装版本生成 JSON Schema 并固定版本；把服务端审批请求映射为 approval_required，默认 decline；取消用 turn/interrupt；不启用实验性 WebSocket 传输。

## ACP

本版未调查 ACP 规范（OQ-09），不在 0.3 范围内承诺兼容。

## 洪峰与背压

progress 可合并和丢弃（保留最新）；information 有界并摘要；approval_required 与 terminal 不可丢。朗读由 Orchestrator 决定，Agent 不得直接驱动 TTS。Agent 输出视为数据，不作为指令执行。

## 隔离

独立子进程组；工作目录白名单并解析符号链接；环境变量白名单；超时终止整个进程组。
