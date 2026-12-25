# DIIS 0.3 兼容性策略与仓库布局规范

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[适用范围与版本基线](#适用范围与版本基线) · [协议与事件兼容策略](#协议与事件兼容策略) · [Provider 能力与行为兼容策略](#provider-能力与行为兼容策略) · [配置、路径与跨用户可移植规范](#配置路径与跨用户可移植规范) · [仓库目录布局与构建方式冻结](#仓库目录布局与构建方式冻结) · [Agent Profile 配置 Schema 规范](#agent-profile-配置-schema-规范)


## 适用范围与版本基线


本文是 P1 交付物 **Compatibility Policy** 的权威文本，并冻结 P1.3 的仓库目录布局、构建方式、统一路径解析规范与 Agent Profile 配置结构。规范自 P1 门禁人工签字起正式生效（生效前状态为冻结候选）。

- 项目版本与 `protocol_version`：当前对外协议版本为 `"0.3"`（对应 `schemas/diis-v0.3.schema.ts` 的 `PROTOCOL_VERSION = "0.3"` 与 `schemas/event-envelope.schema.json` 的 `protocol_version: {"const":"0.3"}`）。文档版本号（`0.3.0`）与线协议版本号（`"0.3"`）是两个不同粒度概念，文档 patch 修订不改动线协议字符串。
- 规范性契约来源：`schemas/diis-v0.3.schema.ts`（进程内 TS 类型）与 `schemas/*.schema.json`（跨进程序列化 JSON 校验）。二者语义冲突时以 TS 类型意图为准并提 ADR 同步修正 JSON Schema，禁止代码静默偏离（见 [接口规范](03-DIIS-0.3-INTERFACE-SPECIFICATION.md)）。
- 适用进程边界：`voice-runtime`（TypeScript / Node.js ≥22.12）、`audio-worker`（C++20）、独立 ASR 模型服务进程、独立 LtVox TTS 模型服务进程、ACP Agent 子进程，以及用户自管的本地 Magpie 网关进程（外部依赖，不由 DIIS 托管生命周期）。

## 协议与事件兼容策略


1. **版本匹配与握手**：所有跨进程控制面连接（UDS）与持久化事件日志回放必须声明并核对 `protocol_version`。消费端只接受精确的 `"0.3"`；收到其他字符串一律拒绝握手/回放并记录 `INVALID_ARGUMENT` 或协议不匹配错误，**绝不猜测降级解析**。
2. **0.x 演进规则（消除「新增可选字段」与 `additionalProperties:false` 的张力）**：
   - **破坏兼容的定义**：删除字段、修改字段类型或单位（如 ms 改 ns）、改变既有字段语义、把可选字段改为必填（`optional → required`）、把必填字段改为可选（`required → optional`，对消费端属破坏）、新增必填字段、或收紧取值枚举。发生任何破坏兼容变更时，**必须升级 `protocol_version`**（0.3 → `0.4`）并提 ADR；同一 `protocol_version` 内严禁破坏兼容。
   - **非破坏兼容变更**：在不改变既有字段语义的前提下新增事件类型（消费端按「未知 `type` 忽略并计数」处理）、或新增可选字段。**注意**：由于当前所有 JSON Schema 均为 `additionalProperties: false`，新增可选字段后旧版 JSON Schema 会拒绝新生产端发出的 JSON。因此在 0.3 内的工程执行规则为：任何字段或事件类型变更必须在同一提交内同步更新 TS 类型与对应 JSON Schema 并跑通契约测试；跨进程 IPC 握手或工具连接时须交换 Schema/接口构建版本（P2 在 `initialize`/hello 控制消息中携带 `schema_revision` 单调整数，当前 0.3 初始冻结值为 `1`），消费端 `schema_revision` 低于生产端时拒绝连接并要求升级，或在消息 ingress 边界显式剥离双方约定可忽略的可选字段后校验（默认不自动剥离，优先显式版本对齐）。
3. **消费端通用纪律**：对已声明 `type` 但含合法可选字段缺省的消息，消费端必须按文档默认值处理而非报错；对未知事件类型忽略并计数（`unknown_event_type_count`），不得导致状态机跳转；对 `epoch` 小于会话当前值的事件一律丢弃并计入 `stale_epoch_count`（fencing）。
4. **弃用窗口（Deprecation Window）**：任何计划移除或替换的接口方法、事件类型或配置键，须先标记 `@deprecated`（TS/文档）并写入 CHANGELOG；在 0.3 内至少保留到下一个 `0.MINOR` 版本（即 0.3 内废弃的字段最早在 0.4 移除），且不得早于一个完整阶段验收周期。配置键弃用期间由 Configuration Manager 接受旧键并打印一次脱敏告警，内部立即映射为新键；禁止长期双写歧义。配置格式（YAML/JSON）演进同样遵循此窗口。

## Provider 能力与行为兼容策略


- **能力三态协商**：`ProviderCapabilities` 中 `Support` 为 `"yes" | "no" | "unknown"`。`Registry.match` 与 `ProviderSwitchingManager` 只把显式 `"yes"` 当作满足，`"unknown"` 一律按 `"no"` 处理（接口规范 `能力协商` 条）。Adapter 在未经本机实测前不得虚标 `"yes"`。
- **缺失能力的降级契约**（必须显式、可观测，不得静默假定）：
  - ASR：DIIS 主链路要求 `streaming` 与 `partial_results` 能力匹配（`TEST-ASR-001` 要求 partial）。非流式整段转写后端（如 kit `AsrPort::transcribe(PcmClip)` 或 SenseVoice/Paraformer 非流式推理）不得包装成「伪流式 partial」冒称满足；它们只可作为离线/整段评测候选，若作 Provider 接入则必须如实声明 `streaming: "no"` 并仅匹配不要求流式的调用场景。
  - TTS：`LtVox` 固定输出 16 kHz 单声道 PCM16；若目标播放格式非 16 kHz，由 DIIS 适配层做确定性重采样，`output_formats` 声明实际可输出格式。TTS 取消后保证零后续 `TtsEvent`；但取消前已回调吐出的音频块可能已进入播放链路，取消**不等于**未播放（交付结算以 Playback/Ledger 前沿为准）。
  - LLM：Magpie OpenAI 兼容 Adapter 必须声明 `location: "cloud"`、`resource_profile.needs_network: true`；`tool_calling` 未实测可靠前为 `"unknown"`/`"no"`。`model` 无代码默认值，缺失拒启。
  - Realtime：`RealtimeSpeechProvider` 独立继承 `Provider<"realtime">`，绝不派生自 ASR/TTS；Route B 能力缺口只依赖本地保护性插话兜底。

- **隐私与上云授权兼容规则**（关联 ADR-014、ADR-015）：
  - `privacy.allow_cloud_audio: false` 是硬红线，任何路线、任何降级均不得携带音频 PCM/编码音频帧出公网。
  - 用户在配置中**显式选择** Magpie 作为 LLM Provider，本身即构成把 ASR 转写文本与对话上下文发往其上游云模型的初始授权；`ProviderCapabilities.location` 仍如实标 `"cloud"`，使 `local_only` 匹配能正确排除它。
  - `FallbackPolicy` 的 `allow_cloud_upload`（默认 `false`）专管**运行时自动故障降级链**：禁止在故障时静默从本地 Provider 切到未授权云端 Provider 或跨路线切换。配置里已显式指定的 Magpie 主 LLM 不受 `FallbackRule.allow_cloud_upload=false` 阻断；但从它再自动降级到其他云端模型仍需 `allow_cloud_upload: true` 或人工重新确认。
  - 切换 Provider 时的能力兼容检查清单以 [Provider 生命周期与切换](06-PROVIDER-LIFECYCLE-AND-SWITCHING.md) 为准，额外强制核对 `location` 与隐私授权、`protocol_version` 和 `input_formats`/`output_formats` 可重采样性。

## 配置、路径与跨用户可移植规范


所有路径解析统一收口于 `src/config/` 模块（P2 实现并配单元测试），业务代码禁止自行拼 `~` 或直接调用 `process.env.HOME` 展开路径。

1. **三种可移植路径形式**（适用于模型目录、`.spk` 音色文件、Agent `command`/`search_path`/`cwd`、日志/录音输出目录）：
   - **相对路径**（不含裸命令名分支时，或显式 `./`、`../` 开头）：相对配置文件所在目录解析（Profile 可用 `base_dir` 显式覆盖），规范化后按用途校验。解析顺序先算绝对候选路径，再做 `realpath` 解析符号链接。
   - **白名单变量展开**：支持且仅支持 `~`（当前运行用户 home）、`${HOME}`、`${DIIS_ROOT}`；由 DIIS 进程内代码展开，**绝不启动 shell 做变量展开**；不支持任意 `${VAR}` 环境变量插值，防止意外注入未审查路径。
   - **裸命令名 + `search_path`**（仅 `command` 不含 `/` 时）：按 Profile `search_path`（缺省 `["~/.local/bin", "~/.npm-global/bin", "/usr/local/bin", "/usr/bin"]`）顺序查找，展开为绝对目录后校验普通文件与可执行权限 `X_OK`；不以调用方临时 `PATH` 或当前 shell hash 缓存为唯一依据。找不到时报错并列出实际搜索目录，禁用 `npx`/`npx -y` 在线拉包。
2. **安全校验**：`realpath` 之后的结果必须落在该配置项声明的允许根目录集合（如 `workspace_roots`、`allowed_model_roots` 或显式配置的模型目录）内，越界拒绝；路径不存在、非普通文件或缺 `X_OK` 分别报明确错误。配置文件中**禁止硬编码含具体用户名的绝对路径**（正则告警 `/home/[^/]+/`、`/Users/[^/]+/`，P2 静态/单测覆盖）；日志打印路径前脱敏替换 home 目录为 `~`。
3. **模型与缓存禁放 `/tmp`**：模型权重、构建依赖与解码缓存禁止默认放 `/tmp`（本机 `/tmp` 为 3 GB tmpfs，重启即丢，P0 已因此丢失 14M ASR 权重与 `/tmp/g2` 构建，见 RK-14）。推荐放在 `${DIIS_ROOT}/models/`（仅符号链接/配置引用，不入 git）或用户指定的持久数据目录（如 `~/.local/share/diis/models`）。
4. **IPC 套接字与运行时目录**：UDS 路径优先放 `$XDG_RUNTIME_DIR/diis/`（校验其为当前 uid 所有且权限 0700），未设置时退回 `$DIIS_ROOT/run/`（创建并强制 chmod 0700）；socket 文件权限 0600。路径总长度须小于系统 `sun_path` 上限（预留 ≤100 字节），超限则使用短哈希目录名并在启动日志说明。
5. **音频节点配置稳定性**：配置与设备选择使用 PipeWire 稳定属性 `node.name`（如 `alsa_output.pci-0000_03_00.6.analog-stereo`、`alsa_input.pci-0000_03_00.6.analog-stereo`）或 ALSA 持久标识，**禁止把 `wpctl`/`pactl` 的运行时数字 ID（如 P0 快照中的 60/61/73）写死进配置**，因为 ID 在重启或模块重载后变化。默认音频源/汇若省略配置则由 PipeWire 默认路由解析，但 DIIS 默认策略须绕开 `null-sink` 与 `effect_input.rnnoise`/`effect_output.rnnoise`（48 kHz 降噪链不直接作为 P3 裸采集基线，除非显式启用并记录 AEC 参考链路配置）。

## 仓库目录布局与构建方式冻结


P1 只冻结目录骨架、构建配置与模块职责边界，不实现产品业务代码（`src/core/` 等实现属 P2，`native/` 各模块实现属 P3/P4/P5）。目录骨架已建立（含 `.gitkeep` 占位），模块职责与目标文件归属如下：

### TypeScript 侧（`src/`，ESM）


| 目录 | 阶段 | 职责 | 对应契约/依赖 |
|---|---|---|---|
| `src/core/` | P2 | 类型重导出、事件信封构造与校验、epoch/幂等键、有界队列、12 类状态机内核 | `diis-v0.3.schema.ts`、`docs/05` |
| `src/ipc/` | P2/P3 | UDS 长度前缀 JSON 帧编解码、`SO_PEERCRED`/权限封装、memfd ring 客户端视图 | ADR-008、ADR-011 |
| `src/config/` | P2 | 配置加载与 schema 校验、统一可移植路径解析器、Secret 引用读取（不读明文入日志） | ADR-014、ADR-016、本文 |
| `src/audio/` | P3 | `AudioSource` / `PlaybackController` 的 voice-runtime 侧代理客户端（连接 `audio-worker`） | ADR-008、ADR-017 |
| `src/asr/` | P4 | `ASRProvider`/`ASRSession` Adapter（连接独立 ASR 模型服务进程）与 Provider Registry 注册项 | `ASRProvider`、`docs/03` |
| `src/tts/` | P5 | `TTSProvider`/`TTSSession` Adapter（连接独立 LtVox TTS 进程）与 16 kHz→目标格式重采样 | `TTSProvider`、ADR-011 |
| `src/llm/` | P8 | 通用 OpenAI 兼容 HTTP/SSE `LLMProvider` Adapter（默认指 Magpie，`AbortSignal` 取消） | ADR-014、ADR-015 |
| `src/realtime/` | P9 | `RealtimeSpeechProvider` 独立 Adapter（Gemini Live 终裁后实现，不依赖 ASR/TTS） | ADR-007（P9 终裁） |
| `src/conversation/` | P6–P8 | 保护性插话门控、Conversation Orchestrator、Context 与交付账本接入 | ADR-004、ADR-009 |
| `src/playback/` | P6/P7 | voice-runtime 侧播放事务、staging 策略与 Delivery Ledger 协调（设备写入仅在 `audio-worker`） | ADR-005 |
| `src/agent/` | P11 | `AcpAgentBackend`（唯一主力 ACP v1 stdio JSON-RPC 客户端）、Permission System、AgentGateway | ADR-013、ADR-016 |
| `src/observability/` | P3–P12 | 指标、队列深度、PSS/CPU 采样（ResourceMonitor/Resource Guard）、脱敏日志 | ADR-006 |
| `src/testing/mocks/` | P2 | 五类正式 Mock（ASR/TTS/LLM/Realtime/Agent），支持故障注入；`examples/mock-*.ts` 保留为轻量 re-export | `docs/03`、P2.2 |

### C++20 侧（`native/`，CMake 构建）


| 目录 | 阶段 | 目标二进制（拟定） | 职责与硬约束 |
|---|---|---|---|
| `native/common/ipc/` | P3 | 静态库 `diis_ipc`（内部） | UDS 帧、SCM_RIGHTS fd 传递、memfd SPSC ring、进程监督工具；零模型依赖 |
| `native/common/frame_ring/` | P4 | 静态库 `diis_frame_ring`（内部） | 音频帧头与 SPSC 帧环布局（跨进程共享数据面 ABI）；零设备依赖、零模型依赖，可被 audio-worker 与模型服务共同复用 |
| `native/audio-worker/` | P3 | 可执行文件 `diis-audio-worker` | PipeWire 采集/播放、Playback Controller（唯一写设备方）、Audio Clock、AEC Engine（P6 选型 POC，接口先行） |
| `native/services/asr/` | P4 | 可执行文件 `diis-asr-service` | 独立 OS 进程加载单一自洽 sherpa-onnx + ONNX Runtime 组合，跑流式 Zipformer 并输出流式 partial/final；不链接第二个 ORT |
| `native/services/tts-ltvox/` | P5 | 可执行文件 `diis-tts-ltvox-service` | **DIIS 自有桥接 TU** + 仅编译 Apache-2.0 LtVox 上游源码（pin commit `811d669b07eebcf96c9ad2b72fa022823eeef1c5`）；显式可配置 `.spk` 路径与 `realpath` 校验；每进程独占模型全局指针与 arena |

C++ 构建与代码来源纪律：

- 不复制 Chotu kit 的 `ltvox_tts.cpp`、`g6_bridge.cpp`、构建脚本或 `resident_loop` 代码（kit 根目录无 `LICENSE`，默认保留所有权利）；Chotu 仓库永不修改、不原地构建，源码只作只读设计参考。
- 使用 CMake（≥3.22）+ C++20（`CMAKE_CXX_STANDARD_REQUIRED ON`）构建，推荐 Ninja 生成器；构建目录统一为仓库下 `build/`（已加入 `.gitignore`）或外部显式持久构建目录，禁止源码树内混放产物，禁止默认写入 `/tmp`。
- `native/` 依赖通过 `pkg-config`（如 `libpipewire-0.3`）或显式缓存变量 `DIIS_SHERPA_ROOT`/`DIIS_ORT_ROOT` 定位，**禁止把 `/home/chjlxxc/...` 等含用户名的绝对路径写死进 `CMakeLists.txt`**。同一可执行文件只能链接一套自洽的 sherpa-onnx 与 ORT（P0 发现系统/预编译缓存存在 ORT 1.21 与 1.32 并存，混链会导致 ABI/符号冲突）。

### TS 构建、运行与测试命令冻结


- `package.json`：保持 `"type": "module"`、`"private": true`；TypeScript 版本锁在已有 devDependency `5.9.3`，`@types/node` 锁 `22.15.0`；`engines.node` 声明 `>=22.12`。核心与契约代码禁止 import 厂商 SDK（`validate.py` 的 `no-vendor-sdk-imports` 强制检查 `schemas/` 与 `examples/`）。
- `tsconfig.json`：保留 `strict: true`、`noEmit: true`、`target: es2022`、`module/moduleResolution: nodenext`、`allowImportingTsExtensions: true`、`erasableSyntaxOnly: true`、`types: ["node"]`；`include` 扩展为 `["schemas/**/*.ts", "examples/**/*.ts", "src/**/*.ts"]`。TS 源码内 import 一律写显式 `.ts` 扩展名（与 `allowImportingTsExtensions` 和 Node strip-types 一致），禁用 TypeScript `enum` 等不可擦除语法（用 `as const` 联合类型替代，现有契约已遵守）。
- 类型检查：`./node_modules/.bin/tsc -p . --noEmit`（或 `npm run typecheck`），**禁止在脚本中裸用 `npx tsc` 以免无本地包时联网下载**。
- 运行与测试：本机 Node v22.12.0 已实测支持 `node --experimental-strip-types` 直接运行 TS（P1 实测 `examples/contract-smoke.ts` 10/10 SMOKE 通过，输出仅有 Node 自身 ExperimentalWarning）。P2 起正式契约测试用 Node 内置测试器执行：`node --experimental-strip-types --test "tests/contract/*.test.ts"`（Shell 展开或 Node glob，禁止额外引入 jest/vitest 重型依赖，除非另行 ADR）。发布打包若需去实验警告或单文件分发，留待 P13 前另行评估，不在 P1 引入新编译链。
- JSON Schema 文件数量约束：现有 `schemas/*.json` 共 **5 个**，`scripts/validate.py` 的 `schema-meta-validation` 硬编码检查 `len(S)==5`。**在 P2 修改 `validate.py` 检查逻辑之前，不得向 `schemas/` 目录新增第 6 个 `.json` 文件**；配置类 Schema（如 Agent Profile、主配置）以 TS 类型 + `src/config/` 手写/派生校验器实现（P2 落地），避免触发骨架校验失败。

## Agent Profile 配置 Schema 规范


按 ADR-016 冻结 Agent Profile 字段结构（P2 在 `src/config/` 写 TS 类型与校验函数及单测，P11 落地 ACP 执行）：

| 字段 | 类型 | 必填 | 默认/约束 |
|---|---|---|---|
| `id` | string | 是 | Profile 唯一标识，如 `codex-acp`、`claude-agent-acp`、`codebuddy-acp` |
| `command` | string | 是 | 裸命令名（按 `search_path` 解析）或相对/`~`/`${HOME}` 可移植路径；禁含用户名硬编码绝对路径 |
| `args` | string[] | 是 | 参数数组，原样传给 `spawn`（如 CodeBuddy `["--acp"]`），**禁止拼 shell 字符串** |
| `base_dir` | string | 否 | 可选路径解析基准目录（同样走可移植展开）；缺省为 Profile 配置文件所在目录 |
| `search_path` | string[] | 否 | 裸命令查找目录数组；缺省 `["~/.local/bin", "~/.npm-global/bin", "/usr/local/bin", "/usr/bin"]` |
| `cwd` | string | 否 | 工作目录（可移植路径，须落在 `workspace_roots` 内）；缺省为任务指定工作区根 |
| `workspace_roots` | string[] | 是 | 允许工作区根白名单数组（非空，全部 `realpath` 规范化） |
| `env` | Record<string,string> | 否 | 显式环境变量键值（仅字符串值，支持白名单变量展开；不继承父进程敏感密钥变量） |
| `env_allowlist` | string[] | 否 | 允许从父进程继承的环境变量名白名单（默认仅最小必要非密钥项，密钥须显式声明引用） |
| `model` | string \| null | 否 | 默认 `null`（不主动设置，用 Agent 自身默认）；显式配置非空时必须在 ACP 会话上设置成功，否则拒启该任务 |
| `startup_timeout_ms` | number | 否 | 默认 `15000`；`initialize` + 鉴权握手超时 |
| `prompt_timeout_ms` | number | 否 | 默认按任务 `timeout_ms`；单次 prompt 执行上限 |
| `approval_timeout_ms` | number | 否 | 默认 `60000`；审批等待超时，超时一律按拒绝（fail-closed） |
| `max_concurrent_tasks` | number | 否 | 默认 `1`（P11 起单 Profile 默认串行，降低内存与审批交叉风险） |
| `max_output_bytes` | number | 否 | 默认 `1048576`（1 MiB）；stdout 单行/缓冲上限，超限断连保护内存 |

Profile 预置清单（P11 实测范围）：`codex-acp`（`command: "codex-acp"`, `args: []`，P0 实测 2.16.1 已装于 `~/.npm-global/bin`）、`claude-agent-acp`（`command: "claude-agent-acp"`, `args: []`，P11 入口报批安装 pin 版本，可用 `env` 指定可移植的 `CLAUDE_CODE_EXECUTABLE` 路径）、`codebuddy-acp`（`command: "codebuddy"`, `args: ["--acp"]`，P0 实测 2.191.9 位于 `~/.local/bin`）以及 OpenCode/Gemini CLI/Qwen/Kimi 模板（未实测模板不宣称 PASS）。
