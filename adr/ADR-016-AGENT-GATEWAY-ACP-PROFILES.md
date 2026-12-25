# ADR-016 Agent Gateway 采用通用 ACP 协议与可移植配置 Profile

> 文档版本 0.3.0 ｜ 状态：见“状态”节 ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)


## 状态


Accepted（设计评审通过；P1 基线复核通过，Agent Profile 字段表与可移植路径规范已在 docs/17 冻结）（日期 2026-12-25）

## 背景


项目方要求 Agent Gateway 能连接「通用的常见主流 Agent」（Q19），而非只绑定 Claude Code 与 Codex 两个写死的工具；Q20 批准以通用 ACP Adapter 为主力，并要求启动命令路径**可跨不同用户名的安装环境复用（使用相对路径/可移植写法）**。

只读调查确认（2026-12-25，E1/E2）：

- **ACP v1**（Agent Client Protocol，`protocolVersion: 1`）为本地子进程 stdio 上的换行分隔 JSON-RPC 2.0，原生定义 `initialize`、按需 `authenticate`、`session/new`（绝对路径 `cwd`）、`session/prompt` ↔ `session/update`（含 `tool_call`/`tool_call_update`）、`session/request_permission`、`session/cancel`（取消后原 prompt 以 `stopReason: "cancelled"` 收尾）。官方提供 TypeScript SDK `@agentclientprotocol/sdk`。
- **原生 ACP**：CodeBuddy（`codebuddy --acp`）、OpenCode（`opencode acp`）、Gemini CLI（`gemini --acp`）、Qwen Code（`qwen --acp`）、Kimi（`kimi acp`）。**桥接 ACP**：Claude Code 经 `claude-agent-acp`（`@agentclientprotocol/claude-agent-acp`，内部基于 Claude Agent SDK），Codex 经 `codex-acp`（桥接 `codex app-server`）。Codex 自带 `codex app-server` 为自有 experimental 协议而非 ACP。
- **本机存量与路径事实**：`codex` 0.179.0 与 `codex-acp` 2.16.1 位于 `~/.npm-global/bin`（不在默认登录 shell PATH 内）；`codebuddy` 2.191.9 位于 `~/.local/bin`；Claude Agent SDK 0.3.346 及其内置 `claude` 2.1.346 二进制已存在；`claude-agent-acp` 尚未安装。`~/.local/bin` 软链在不同执行上下文中的可见性不稳定。
- `TEST-AGT-001..009` 与 `TEST-SEC-001..004` 检验的是通用 `AgentBackendPort` 行为与安全边界，不绑定特定 Agent 产品。

## 问题


如何用一套可维护的协议实现连接尽量多的主流 Agent，同时保持 DIIS 的权限审批权威、生命周期独立于语音播放的原则、跨用户名安装的可移植启动路径以及 P11 真实后端验收可落地？

## 决策


1. **一套通用 ACP Adapter 为主力**：在 `src/agent/` 实现唯一的通用 **ACP v1 stdio JSON-RPC 客户端 Adapter**（`AcpAgentBackend`，实现 `AgentBackendPort`），按 `initialize` 协商的 `protocolVersion` 与 capabilities 分支处理可选能力。写 ADR 关闭 OQ-09。今后接入原生或桥接支持 ACP 的主流 Agent，只需新增一个 **Agent Profile 配置**，不为每家 Agent 单独写一套 TS 后端类。`docs/08` 原先规划的「Claude Agent SDK `canUseTool` 直写客户端」与「Codex `app-server` 直写客户端」降为**备选兜底**：仅在 P11 实测证明 ACP 桥接丢失关键权限或取消语义时启用，且必须先提交偏差 ADR 并经批准。
2. **Agent Profile 配置模型**：每个 Profile 声明 `id`、`command`、`args`（数组，不拼 shell 字符串）、可选 `search_path`（目录数组）、`cwd`（工作目录）及允许的 `workspace_roots` 白名单、最小 `env` 白名单、可选 `model`、超时与并发上限。P11 预置 Profile：
   - **Codex**：`command` 指向 `codex-acp`（经下述可移植路径规则解析），已在 P11 真实验收范围内。
   - **Claude Code**：`command` 指向 `claude-agent-acp`（P11 入口向用户报批安装 pin 版本的 `@agentclientprotocol/claude-agent-acp` npm 包；所需 `CLAUDE_CODE_EXECUTABLE` 可经 env 变量配置并支持主目录变量展开），在 P11 真实验收范围内。
   - **CodeBuddy**：`command` 为 `codebuddy`、`args: ["--acp"]`（原生 ACP；若改用 `codebuddy-acp-server` 桥接须显式传 `--acp-version v1`），P11 做真实冒烟验证。
   - **其他主流 Agent 模板**：OpenCode（`acp`）、Gemini CLI（`--acp`）、Qwen Code（`--acp`）、Kimi（`acp`）等以配置模板交付并附说明，未在 P11 实测的 Profile 不宣称 PASS。
3. **可移植路径解析（Q20 修订，跨用户名安装友好）**：配置与代码中**禁止硬编码含具体用户名的绝对路径**（如 `/home/chjlxxc/...`）。`command`、`search_path`、`cwd` 与 `env` 值支持三种可移植形式，并在 `spawn` 前由 DIIS 进程内解析为真实绝对路径：
   - **相对路径**（如 `./bin/agent-bridge`）：相对**配置文件所在目录**解析（可用显式 `base_dir` 覆盖）；`realpath` 规范化后校验存在性与可执行权限（`X_OK`），越出声明的允许目录则拒绝。
   - **主目录与环境变量展开**（如 `~/.npm-global/bin/codex-acp`、`${HOME}/.local/bin/codebuddy`）：仅由 DIIS 展开 `~`（当前运行用户的 home）、`${HOME}`、`${DIIS_ROOT}` 白名单变量，**绝不调用 shell 展开**。
   - **裸命令名 + 显式 `search_path`**（`command` 不含 `/`，如 `"codex-acp"`）：只按 Profile 或全局配置的 `search_path` 顺序查找（默认 `["~/.local/bin", "~/.npm-global/bin", "/usr/local/bin", "/usr/bin"]`），**不以调用方临时 PATH 或软链可见性为唯一依据**；全部找不到则启动失败并列出实际搜索目录。
   解析完成后统一以 `{ shell: false, cwd: <解析后绝对路径>, env: <最小白名单环境，PATH 由 search_path 绝对路径拼接> }` 启动，禁用 `npx` 在线拉包；子进程放入独立进程组，超时终止整个进程组。日志只记录脱敏后的命令与路径解析结果。
4. **权限与非语音审批映射**：DIIS Permission System 是唯一权限裁决方（`docs/08` 权限表不变：写文件、Shell、网络、删除/推送/支付/发消息默认拒绝、每次审批；高风险须非语音确认）。ACP `session/request_permission` 映射为 DIIS `approval_required`，走 ADR-013 的回环 Web 控制台或 CLI（`agent.approval_decision`）。DIIS **只回传 `allow_once` 或 `reject_once` 对应的 `optionId`**（若后端 options 中无 `allow_once` 则回 `cancelled` 并视为拒绝），**绝不回传 `allow_always` / `reject_always`**；审批超时按拒绝处理（fail-closed）。若后端支持 session 权限模式配置，设为需逐次询问模式，禁止 bypass/auto-approve 模式。明确记录 ACP `cwd` 白名单是工作目录约束而非系统沙箱，防越权依赖逐次权限审批、最小环境变量与进程组隔离。
5. **生命周期与取消**：语音插话、TTS 取消、Provider 切换与播放停止均**不发送 `session/cancel`**（维持 Agent 生命周期独立于播放）。只有用户显式发起且经 ADR-013 非语音确认的任务取消命令才触发取消：向未决 `session/request_permission` 回 `cancelled`，发送 `session/cancel` 通知，等待原 `session/prompt` 以 `stopReason: "cancelled"` 返回（超时后终止整个子进程组）；取消后迟到的 `session/update` 只记录不朗读。`idempotency_key` 与 epoch 规则沿用 `docs/08`。
6. **模型指定（与 Q17 一致）**：Profile 的 `model` **不设代码默认值**。未配置时使用 Agent 自身默认模型；显式配置时，在 `session/new` 后优先通过 ACP `configOptions`（`category: "model"`，经 `session/set_config_option`）或 `modes` 设置；后端不支持指定模型时明确报错拒绝启动该任务，**不静默忽略用户指定的模型**。
7. **P11 路线与验收口径**：`docs/10` P11 WBS 改为 `P11.1 Mock Agent；P11.2 通用 ACP AgentBackend；P11.3 预置 Profile 集（Codex / Claude Code / CodeBuddy 等）；P11.4 权限与非语音审批`。交付物相应改为 Mock Agent、通用 ACP Adapter、预置 Profile 集、Permission System、Task Lifecycle、Agent Integration Report。`TEST-AGT-001..009` 按「Mock 后真实」在 **Codex（`codex-acp`）与 Claude Code（`claude-agent-acp`）** 两个真实后端上实测，CodeBuddy 做真实冒烟；`TEST-SEC-001..004` 全部 PASS。若 P11 入口 `claude-agent-acp` 安装或鉴权受阻，对应真实测试如实标 `BLOCKED` 并附证据、停下报告用户；进入 P12 须用户在 `lifecycle/P11/04-DEVIATIONS-AND-DECISIONS.md` 书面批准偏差，严禁伪造 PASS。

## 替代方案


- 为 Claude Code（Agent SDK）与 Codex（`app-server`）各写一套原生专用客户端：仅覆盖两个工具，不满足「通用主流 Agent」，且三套权限/取消状态机维护成本高（保留为偏差兜底）。
- 所有 Agent 一律用 Claude/Codex 各自私有协议硬编码命令拼接 shell 字符串：命令注入与跨平台/跨用户路径问题严重。
- 强制 `command` 只能写死绝对路径（Q20 原推荐被项目方修订）：换用户名或换安装位置即失效，故改为可移植相对路径/主目录变量/`search_path` 解析、运行时再解析为绝对路径。

## 优点


一套协议栈覆盖 7 种以上主流 Agent，新接 Agent 只改配置；权限裁决与 `allow_always` 持久化收口在 DIIS，避免桥接适配器放行策略差异；可移植路径规则既消除用户名硬编码，又避免运行时 shell/PATH 随机性；Codex 桥接器本机已具备，Claude 桥接包体积小、不引入常驻本地模型。

## 缺点


引入 ACP 桥接层带来跨版本耦合（桥接器与 Claude SDK / Codex 版本需配对，P11 须 pin 版本并做冒烟）；ACP 的 `request_permission` 粒度依赖各桥接器上报质量（例如文件 diff 与 shell 命令归类不一）；P11 需下载一个额外 npm 桥接包并单独报批；配置路径解析器需写专门单测覆盖相对路径、`~` 展开、符号链接与不存在路径。

## 接口影响


不改变 `schemas/diis-v0.3.schema.ts` 中 `AgentBackendPort` 的公开契约签名。新增内部模块 `AcpAgentBackend` 与配置 schema（Agent Profile、全局 `search_path`）；ADR-013 的 `agent.approval_decision` 控制命令用于审批 `request_permission` 与确认任务取消。`docs/08`、`docs/10` P11、`lifecycle/P11/00-PHASE-PLAN.md`、`prompts/PHASE-11-AGENT-GATEWAY.md` 同步更新。

## 迁移策略


P1 冻结 Agent Profile 配置 schema 与路径解析规则；P2 用 Mock Agent 固化 `AgentBackendPort` 契约与故障注入；P11 依次实现通用 ACP 客户端 → 权限/取消映射单测（含伪造 allow_always 拒绝测试）→ Codex Profile 联调 → Claude Profile（报批安装后）联调 → CodeBuddy 冒烟与其余 Profile 模板 → 真实 `TEST-AGT` 与 `TEST-SEC` 验收。

## 验收要求


关闭 OQ-09；P11 `TEST-AGT-001..009`（Mock + Codex 真实 + Claude 真实，或经用户书面批准偏差的如实 BLOCKED）与 `TEST-SEC-001..004`；路径解析器单测（相对路径、`~`/`${HOME}`/`${DIIS_ROOT}` 展开、`search_path` 裸名解析、禁止硬编码用户名路径的静态检查）全部 PASS。
