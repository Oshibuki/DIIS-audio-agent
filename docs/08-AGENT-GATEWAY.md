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

自 [ADR-016](../adr/ADR-016-AGENT-GATEWAY-ACP-PROFILES.md) 起，Claude Code **默认通过 `claude-agent-acp` 桥接器走通用 ACP Adapter** 接入（P11 入口报批安装 pin 版本包），不单独维护一套 TS 专用后端类。权限上仍遵循 R-02（E1）的安全意图：禁止 bypassPermissions、不预置自动放行 Bash/Write/Edit 的 allow 项、审批请求全部经 DIIS Permission System 与非语音确认裁决。

仅当 P11 实测证明 `claude-agent-acp` 丢失关键权限或取消语义时，才启用原 R-02 原生 Claude Agent SDK 适配（`canUseTool` 接审批流、hooks/deny 硬限制、检查项目级 `settings.json` 的 allow 规则），且必须先写偏差 ADR 经批准。

## Codex Adapter

自 ADR-016 起，Codex **默认通过 `codex-acp` 桥接器走通用 ACP Adapter** 接入（本机 `codex-acp` 已具备，Profile 用可移植路径解析定位）。不启用实验性 WebSocket 传输。

仅当 P11 实测证明 `codex-acp` 丢失关键权限或取消语义时，才启用原 R-03（E1）原生 `codex app-server` stdio JSON-RPC 适配（按安装版本固定 Schema、审批请求默认 decline、取消用 `turn/interrupt`），且必须先写偏差 ADR 经批准。

## ACP

OQ-09 已关闭（ADR-016 Accepted）：**通用 ACP v1 stdio JSON-RPC Adapter 是 Agent Gateway 的主力协议实现**。

- **协议与生命周期**：本地子进程 stdio 换行分隔 JSON-RPC 2.0，`initialize` 协商 `protocolVersion: 1` 并读取 capabilities（stdout 只跑协议帧，stderr 收日志）；`session/new`（`cwd` 为解析后的绝对路径）→ `session/prompt` ↔ `session/update`（`tool_call`/`tool_call_update` 映射为有界 progress/information，映射规则不得把 Agent 输出当作可执行指令）。可选用官方 `@agentclientprotocol/sdk`（pin 版本）或经契约测试验证的轻量 JSONL 客户端。
- **Agent Profile**：每个主流 Agent 用一份配置描述（`id`、`command`、`args`、`search_path`、`cwd`/`workspace_roots`、`env` 白名单、可选 `model`、超时），不为每家写独立 TS 类。P11 预置：Codex（`codex-acp`）、Claude Code（`claude-agent-acp`）、CodeBuddy（`codebuddy --acp` 原生 ACP；若用 `codebuddy-acp-server` 须加 `--acp-version v1`）；另交付 OpenCode、Gemini CLI、Qwen Code、Kimi 配置模板。
- **可移植路径解析（跨用户名安装）**：禁止硬编码含用户名的绝对路径（如 `/home/<name>/...`）。`command`/`search_path`/`cwd`/`env` 支持：① 相对路径（相对配置文件目录或显式 `base_dir`，`realpath` 后校验允许范围与 `X_OK`）；② 主目录/白名单变量展开（`~`、`${HOME}`、`${DIIS_ROOT}`，由进程内展开）；③ 不含 `/` 的裸命令名按显式 `search_path`（默认 `~/.local/bin`、`~/.npm-global/bin`、`/usr/local/bin`、`/usr/bin`）顺序查找，不依赖调用方临时 PATH 或 `npx` 在线拉包。统一解析为真实绝对路径后以 `shell: false` 启动，`env.PATH` 由 `search_path` 绝对路径拼接，日志只记脱敏结果。
- **权限映射**：`session/request_permission` → DIIS `approval_required` → [ADR-013](../adr/ADR-013-LOCAL-CONTROL-AND-APPROVAL-UI.md) 非语音 Web/CLI 审批。DIIS **只回 `allow_once` 或 `reject_once` 的 `optionId`**（无 `allow_once` 则回 `cancelled` 视为拒绝），**绝不回传 `allow_always`/`reject_always`**，超时拒绝（fail-closed）。后端若支持权限模式设置则设为逐次询问模式。
- **模型指定**：Profile `model` 无代码默认值；显式配置时在 `session/new` 后经 `session/set_config_option`（`category: "model"`）或 `modes` 设置，不支持则报错拒绝执行该任务，不静默忽略。
- **取消**：插话、TTS 取消、Provider 切换绝不发 `session/cancel`；仅用户显式任务取消（经非语音确认）才发送，同时把未决权限请求回 `cancelled` 并等待原 prompt 返回 `stopReason: "cancelled"`（超时杀整个进程组），容忍取消后迟到的 `session/update`（只记录不朗读）。

## 洪峰与背压

progress 可合并和丢弃（保留最新）；information 有界并摘要；approval_required 与 terminal 不可丢。朗读由 Orchestrator 决定，Agent 不得直接驱动 TTS。Agent 输出视为数据，不作为指令执行。

## 隔离

独立子进程组；工作目录白名单并解析符号链接；环境变量白名单；超时终止整个进程组。

注意：ACP 协议中的 `cwd` 字段只是会话工作目录参数，**不是操作系统级沙箱**。Agent 子进程默认仍在宿主机用户身份下执行，因此防越权依赖「逐次权限审批（只回 once）+ 工作目录与环境变量白名单 + 最小权限运行」，不得以「已设置 cwd」宣称工具访问被物理隔离。
