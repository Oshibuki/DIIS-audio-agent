# DIIS 0.3 开发路线与行动纲要

> 文档版本 0.3.6 ｜ 状态：Draft ｜ 更新：2026-12-27 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[1. 总体定位与不可违背基线](#1-总体定位与不可违背基线) · [2. ADR 决策基线总表](#2-adr-决策基线总表) · [3. 目标运行拓扑与代码目录基线](#3-目标运行拓扑与代码目录基线) · [4. 阶段依赖、关键路径与并行窗口](#4-阶段依赖关键路径与并行窗口) · [5. 分阶段行动纲要（P0–P13）](#5-分阶段行动纲要p0p13) · [6. 跨阶段外部资源与授权清单](#6-跨阶段外部资源与授权清单) · [7. 工程治理、证据链与 Git / GitHub Issues 规则](#7-工程治理证据链与-git--github-issues-规则) · [8. 风险与回退预案汇总](#8-风险与回退预案汇总) · [9. 确认后的立即行动顺序（本轮最终确认后执行）](#9-确认后的立即行动顺序本轮最终确认后执行) · [附录：GitHub Issue 映射](#附录github-issue-映射)


> 本文是设计评审（`grill-with-docs` Round 1–4，Q1–Q21）的最终共识汇总与执行路线，与 [Roadmap 与 WBS](10-ROADMAP-AND-WBS.md) 配套使用。阶段状态、验收结论与证据链的权威来源仍是仓库内文件（`docs/10`、`lifecycle/`、`traceability/`、`evidence/`），GitHub Issues 仅用于跨会话任务追踪。领域术语以根目录 [GLOSSARY.md](../GLOSSARY.md) 为准。

## 1. 总体定位与不可违背基线


- **项目定位**：DIIS 0.3 是 Linux 优先、设备无关、Provider 可插拔的全双工语音与 Agent 运行时——DIIS 管理音频、会话、状态、事件、任务和交付，Provider 提供模型能力。项目范围限定为**个人/非商业研究**（ADR-010），不作为可商用交付物宣称。
- **唯一目标设备（Target Device）**：本机 AMD Ryzen 7 7840HS（Radeon 780M 核显）/ Deepin 25 / PipeWire 1.6.4，可见内存约 12 GiB。所有 E4 目标设备实测均在本机完成；测试音频固定绑定物理 HDA source/sink，绕开 `effect_output.rnnoise` 虚拟源（除非测试显式声明链路）。
- **十项核心不变量**（任何阶段实现与优化都不得突破）：
  1. PCM 音频流不进 JSON Event Bus（数据面走 memfd SPSC ring，控制面走长度前缀 JSON）。
  2. Route B 的 `RealtimeSpeechProvider` 是独立接口，不继承 ASR/TTS。
  3. 核心代码不直接 import 厂商 SDK（厂商能力一律经 Adapter 隔离）。
  4. AEC 未收敛 / 存在参考缺口 / 代次不匹配时，禁止裸 VAD 自动打断，进入 `Explicit Stop Only` 策略。
  5. `Stop Accepted`（停止已受理）不等于 `Physical Silence`（物理静音）。
  6. 生成不等于交付：交付状态为 HEARD / UNCERTAIN / UNHEARD，由 Delivery Ledger 幂等结算，对话历史只纳入实际交付内容。
  7. Agent 生命周期独立于语音播放：插话、TTS 取消、Provider 切换均不取消 Agent 任务；取消 Agent 须显式意图并经确认。
  8. 所有队列有界（progress 可合并、information 有界摘要、approval_required 与 terminal 不可丢）。
  9. 本地→云端降级或跨路线降级必须显式授权，不得静默降级；`ProviderCapabilities.location` 必须如实反映真实推理位置。
  10. 未经实测不得写 PASS；`E1` 官方声明 / `E2` 源码静态不得替代 `E4` 目标设备实测。

## 2. ADR 决策基线总表


设计评审中 Q1–Q21 的结论已全部落入以下 ADR（目录见 [ADR-INDEX](../adr/ADR-INDEX.md)）：

| ADR | 核心决策 | 状态 |
|---|---|---|
| ADR-001 | Provider 中立架构 | Accepted |
| ADR-002 | 双轨语音路线（Route A 级联 + Route B 实时） | Accepted |
| ADR-003 | 音频时间基准与事件身份 | Accepted |
| ADR-004 | AEC 保护插话；选型附本机缺 dev 头文件说明（见 OQ-07） | Accepted / 选型 Proposed |
| ADR-005 | Playback Delivery Ledger（HEARD/UNCERTAIN/UNHEARD） | Accepted |
| ADR-006 | 350 MB 预算 = `voice-runtime` + `audio-worker` 的 PSS 合计（模型与 Agent 进程不计） | Accepted |
| ADR-007 | Gemini Live 传输（原则认可 BidiGenerateContent WebSocket，预留 Interactions profile；P9 入口终裁） | Proposed |
| ADR-008 | 双进程拓扑与 IPC（UDS 0700 + `SO_PEERCRED` 控制面；memfd `SCM_RIGHTS` 数据面） | Accepted |
| ADR-009 | 阶段交付缺口：P6 最小 stop/前沿回执，P7 完整 Playback 事务与 Ledger，P8 真实 LLMProvider | Accepted |
| ADR-010 | 目标设备为本机 7840HS、物理 HDA 测试、Gemini Live 允许 BLOCKED、非商业研究范围（含 AISHELL-3 CC BY-NC-ND 4.0 风险） | Accepted |
| ADR-011 | `voice-runtime` TS/Node 22+ + `audio-worker` C++20；关闭 OQ-10；Chotu/LtVox 外部独立 TTS 进程适配（不改其仓库、不整段复制无 LICENSE 代码） | Accepted |
| ADR-012 | 阶段门禁按依赖表执行（非一刀切串行），P4 与 P5 在 P3 后可并行 | Accepted |
| ADR-013 | 非语音确认入口：仅绑 `127.0.0.1` 的 Web 控制台（0600 随机 token 鉴权）+ 等价 CLI，共用内部控制命令；关闭 OQ-14 | Accepted |
| ADR-014 | 默认 LLM 走本机 Magpie 网关（OpenAI 兼容 SSE，`127.0.0.1:3425/v1`），`location: "cloud"`、`needs_network: true`；`model` 不设代码默认值、缺失拒启；弃用 Lemonade；音频不外发 | Accepted |
| ADR-015 | `TEST-SEC-002` 改为 Profile A（默认无音频外发 + 白名单公网上游）与 Profile B（`local_only` 离线 profile 公网出站连接=0）双判据 | Accepted |
| ADR-016 | Agent Gateway 主力为通用 ACP v1 stdio Adapter + 可移植 Agent Profile；关闭 OQ-09；原生 SDK/app-server 客户端仅作经偏差 ADR 批准的兜底 | Accepted |

**Open Questions 收口状态**：

- 已关闭：OQ-03（前提修正为 LtVox 许可证而非 CosyVoice）、OQ-09（ACP 纳入，ADR-016）、OQ-10（语言选型，ADR-011）、OQ-14（非语音交互入口，ADR-013）。
- P0 关闭/复核：OQ-01（本机硬件与 PipeWire 清单，P0 出报告后关闭）、OQ-02（Chotu 接口与取消能力，预审结论由 P0 正式入档）。
- 按阶段推进：OQ-04/05/06（Gemini Live 接口细节、配额、地区，P9）、OQ-07（AEC 方案 POC，P6，倾向进程内 WebRTC APM、PipeWire 模块对照，Q12）、OQ-08（耳机低回声独立策略，P6）、OQ-11（延迟/误触发阈值实测后冻结，P6/P12）、OQ-12（P4/P5 同集候选对比，口径见下文）。
- 已明确的 Q18 口径：`TEST-TTS-007` 验证切换边界无重叠，用两个独立 TTS 实例（如 LtVox 实例 A/B）或「实例 + Mock TTS」故障注入实测；第二真实引擎的同集选型评估作为 P5 报告项，不硬绑重型模型下载（权重下载另需批准）。

## 3. 目标运行拓扑与代码目录基线


```mermaid
flowchart TB
  subgraph Host["本机 Target Device (7840HS / Deepin 25 / PipeWire 1.6.4)"]
    subgraph VR["voice-runtime (TS / Node 22+ 进程)"]
      CFG[Configuration Manager + Registry]
      ORC[Conversation Orchestrator]
      PC[Playback Controller + Delivery Ledger]
      AGW[Agent Gateway: 通用 ACP Adapter + Profiles]
      UI["本地控制入口: 127.0.0.1 Web (0600 token) + CLI"]
    end
    subgraph AW["audio-worker (C++20 进程)"]
      PW[PipeWire Capture/Playback + Audio Clock]
      AEC[WebRTC APM AEC 首选 / PipeWire 对照]
    end
    ASR["本地 ASR 独立进程 (P4, Zipformer zh int8 基线)"]
    TTS["本地 TTS 独立进程 (P5, LtVox 外部适配)"]
    MP["Magpie 网关 127.0.0.1:3425/v1 (上游为云端 LLM)"]
    EXT["Agent 子进程组 (codex-acp / claude-agent-acp / codebuddy --acp ...)"]
  end

  VR <-->|"控制面 UDS JSON + 数据面 memfd ring"| AW
  VR -->|"本地 UDS/stdio/HTTP (PCM 不进 JSON Event Bus)"| ASR
  VR -->|"流式 PCM"| TTS
  VR -->|"文本 SSE (audio 不外发)"| MP
  AGW -->|"ACP v1 stdio JSON-RPC"| EXT
  UI -->|"playback.explicit_stop / agent.approval_decision"| VR
```

- **内存预算口径**：350 MB 指 `voice-runtime` + `audio-worker` 的 PSS 合计；ASR、TTS 独立模型服务进程与 Agent 子进程单独统计 PSS，但整机叠加仍需遵守 12 GiB 可见内存约束（注意本机 Magpie 常驻进程自身 RSS 约 320 MB，不重复计入 DIIS 350 MB，但在 Soak 总内存观察中注明）。
- **代码布局基线**（Q14 批准，按 ADR-014/016 更新职责描述；保持 `schemas/`、`examples/`、`tests/` 顶层文件名不动）：

```text
src/                        # TypeScript / Node 22（voice-runtime 侧）
  core/                     # 事件信封、状态机、Delivery Ledger、TurnDecision 门控、Registry/Switching/Fallback
  orchestrator/             # ConversationOrchestrator、Context 与摘要
  llm/                      # OpenAI 兼容流式 SSE LLMProvider Adapter（默认接本地回环 Magpie，cloud 标签）
  agent/                    # Agent Gateway、ACP v1 客户端、权限与非语音审批、Agent Profile 与可移植路径解析
  providers/bridge/         # 连接本地模型服务 / audio-worker 的 TS 桥接客户端
  testing/mocks/            # P2 正式 Mock（examples/mock-*.ts 改为轻量 re-export，兼容现有校验）
native/                     # C++20 / CMake
  audio-worker/             # PipeWire 采集播放、Playback Controller、AEC、Audio Clock、memfd ring
  services/asr/             # 本地 ASR 独立模型服务（sherpa-onnx，P4）
  services/tts-ltvox/       # 本地 TTS 独立模型服务（LtVox 外部适配，P5）
tests/
  contract/                 # 正式契约测试套件（P2，所有 Provider 共用）
  unit/                     # TS 核心单测（Node 22 内置 node:test，含属性测试）
  fixtures/                 # 夹具 JSON 清单与合成正弦夹具（真实录音不入库）
```

- **测试工具链**：TS 侧用 Node 22 内置 `node:test`（不额外拉测试框架依赖）；C++ 侧用轻量自包含断言测试或 CMake `ctest`。
- **配置路径可移植性（Q20 修订）**：所有配置中的路径（LLM、模型目录、Agent `command`/`search_path`/`cwd`/`env`）禁止硬编码 `/home/<具体用户名>`，统一支持相对配置文件路径、`~`/`${HOME}`/`${DIIS_ROOT}` 变量展开与显式 `search_path` 裸名查找，由 DIIS 进程内解析后再启动进程（详见 ADR-016 第 3 条）。

## 4. 阶段依赖、关键路径与并行窗口


```mermaid
flowchart LR
  P0[P0 只读调查] --> P1[P1 架构接口冻结]
  P1 --> P2[P2 契约与 Mock]
  P2 --> P3[P3 Linux Audio POC]
  P3 --> P4[P4 ASR Provider]
  P3 --> P5[P5 TTS Provider]
  P4 --> P6[P6 AEC 与插话]
  P5 --> P6
  P6 --> P7[P7 Playback 与交付]
  P7 --> P8[P8 编排与真实 LLM]
  P8 --> P9[P9 Gemini Live 可选支线]
  P9 --> P10[P10 切换与降级]
  P10 --> P11[P11 Agent Gateway]
  P11 --> P12[P12 性能与 Soak]
  P12 --> P13[P13 发布验收]
```

- **关键路径**：`P0 → P1 → P2 → P3 → (P4/P5 中较长者) → P6 → P7 → P8 → P9 → P10 → P11 → P12 → P13`。
- **并行规则（ADR-012）**：只有依赖表上的前置阶段验收通过（Documentation Gate + 人工签字）后，下游实现才可开始。P3 签字后 P4 与 P5 并行推进，二者都通过后 P6 才能入口。
- **P9 支线的特殊规则**：P9 真实 Gemini API 用例允许 `BLOCKED`（无 Key/地区网络/上传授权时，完成 Adapter 代码与非云端帧回放测试，真实 API 用例如实标 BLOCKED，不伪造 PASS）；进入 P10 前须经用户批准「以 Mock 进行 P10 切换测试」并记录书面偏差（ADR-010、docs/10 依赖表）。
- **禁止跳门禁**：任何「先做下一阶段、回头补签上一阶段」的做法，除非有用户书面批准的偏差记录（写入对应阶段 `04-DEVIATIONS-AND-DECISIONS.md`），否则一律不允许。

## 5. 分阶段行动纲要（P0–P13）


### P0 项目基线与只读调查


- **入口条件**：无前置阶段；行动纲要获用户最终确认；基线本地 commit 完成（保证 DIIS 仓库在 P0 起点干净可追溯）。
- **关键行动**：
  1. P0.1 只读采集 OS/Kernel、PipeWire/WirePlumber 版本、`wpctl status`、`pw-dump`（只读）、`pactl` 只读信息，确认物理 HDA source/sink 参数与 `rnnoise` filter-chain 挂载点。
  2. P0.2 只读采集 CPU（lscpu）、内存（free / meminfo）、GPU（lspci / sysfs / glxinfo 只读）、网络连通概况（不扫描外部主机）；核实 USB 声卡是否已插入、查找本地 Zipformer 与 LtVox 权重存量。
  3. P0.3 只读审计 Chotu kit 仓库（`/home/chjlxxc/CodeBuddy/chotu-cn-coding-agent-kit`）：记录调查前后 `git status`（必须逐字节一致）；核实 LtVox 构建产物、`ltvox_tts` / `ch8_say_utf8` 符号、12.5 ms 回调、中止返回值与信号取消机制、ORTruntime 版本（核对 GCC 12 ABI 约束）。
  4. P0.4 盘点系统动态库（`libpipewire`、`libwebrtc-audio-processing-1`、`libonnxruntime`、sherpa-onnx）、许可证文件与模型训练语料授权（AISHELL-3 CC BY-NC-ND 4.0、kit 缺 `LICENSE` 事实）、Common Voice zh-CN 语料条数与说话人数（`~/chotu_eval` 400 clean + 100 challenge，核对能否支撑 `zh-base` 200 条 ≥10 说话人及 `zh-num`/`zh-mix`/`zh-proper` 子集）、运行中服务（Magpie 监听地址与模型清单快照，不读密钥明文）。
  5. 只读核对本机可用 Agent 后端入口（`codex-acp`、`codebuddy`、Claude SDK 内置 `claude` 路径存在性，不启动任何 Agent 任务、不消耗推理配额）。

- **交付物与验收**：六份报告写入 `evidence/p0/`（环境调查报告、源码调查报告、依赖与许可证报告、硬件能力报告、风险登记表更新、项目基线）；每条结论标注 E1/E2/E4(只读环境采集) 证据；填写 `lifecycle/P0/00–06`，在 `04-DEVIATIONS-AND-DECISIONS.md` 记录 Q9 批准的解释（prompt 中「禁止在现有仓库内创建任何文件」仅约束外部仓库与系统配置，DIIS 自身允许写 `evidence/p0/` 与 `lifecycle/`；外部仓库 git status 前后一致）；登记 Evidence Ledger 并关闭 OQ-01、OQ-02（或如实标 BLOCKED）；跑 `finalize.py` + `validate.py` 且 `TOTAL_FAIL 0`。
- **需用户批准/签字**：确认 P0 门禁材料并**人工签字**后才允许进入 P1；期间外部仓库与系统配置严格只读、不录音、不 sudo、不下载。

### P1 架构和接口冻结


- **入口条件**：P0 门禁人工签字通过。
- **关键行动**：
  1. P1.1 对照 P0 基线复核 PRD、系统架构、接口规范、状态机、事件协议；把 ADR-014/015/016 的新口径同步进 `docs/01`（如 PRD 仍写全本地 LLM 或 Lemonade 处）、`docs/03`、`docs/04`（架构图补非语音控制入口与本地模型/外部 Agent 进程边界）与 `docs/12`。
  2. P1.2 复核全部 ADR 状态：ADR-007 维持原则方向留 P9 终裁，其余阻塞性 ADR 无未裁决 Proposed；ADR-006/008/009/010–016 去掉「待 P1 复核」标记或记录复核结论。
  3. P1.3 冻结 `src/` 与 `native/` 目录骨架、CMake/TS 构建方式（`tsconfig.json`、包配置）、**统一路径解析模块规范**（跨用户名可移植）与 Agent Profile 配置 schema。
  4. P1.4 制定 0.3 接口与事件兼容策略（`protocol_version: "0.3"`、向后兼容与弃用窗口）。

- **交付物与验收**：冻结后的 PRD/架构/接口/状态机/事件协议/兼容性策略；审查记录有签字人；`npx tsc -p .` 与 JSON Schema 校验通过、`validate.py` 全绿。
- **需用户批准/签字**：接口冻结审查签字；任何 P0 事实推翻原假设时需提偏差/修订 ADR。

### P2 Contract 与 Mock


- **入口条件**：P1 接口冻结签字通过。
- **关键行动**：
  1. P2.1 实现 `src/core/` 类型、事件信封校验、状态机、有界事件队列与幂等/epoch 机制。
  2. P2.2 在 `src/testing/mocks/` 实现五类正式 Mock（ASR/TTS/LLM/Realtime/Agent），支持延迟、丢帧、超时、崩溃、部分结果与迟到事件故障注入；将 `examples/mock-*.ts` 改为轻量 re-export 以兼容现有 `validate.py` 检查与契约冒烟。
  3. P2.3 建立 `tests/contract/` 共用契约测试套件（基于 `node:test`）与 `tests/fixtures/` 合成夹具；写配置路径解析器单测（相对路径、`~`/`${HOME}` 展开、`search_path` 裸名、`realpath` 与 `X_OK` 校验）。
  4. P2.4 跑出自动化测试报告与证据记录，更新 `tests/acceptance-test-matrix.md` 对应 `TEST-CON-001..008` 为 PASS 并填 Evidence ID。

- **交付物与验收**：`TEST-CON-001..008` 全部 PASS；Mock 支持故障注入；无厂商 SDK import（核心侧）。
- **需用户批准/签字**：P2 Documentation Gate 人工签字（无需外部硬件或模型下载）。

### P3 Linux Audio POC


- **入口条件**：P2 门禁通过；**硬件前置检查**：当前无 USB 声卡，按 [ADR-017](../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) 采用 Profile V（专用 PipeWire 虚拟节点断连/重建）作为本机替代判据，物理 USB Profile U 记为未覆盖而非阻塞。
- **关键行动**：
  1. P3.1–P3.2 实现 C++20 `audio-worker`（PipeWire 采集/播放、无锁/有界缓冲）与 TS 控制桥（UDS JSON + memfd SPSC ring，`SO_PEERCRED` 与 0700 socket 权限）；绑定物理 HDA source/sink。
  2. P3.3 实现 Audio Clock、单调 sample cursor、时间戳映射与漂移监测。
  3. P3.4 实现热插拔检测与自动重连恢复；实现 CLI 显式停止最小内核（ADR-013，供后续 `explicit_stop_only` 复用）。
  4. 在目标设备执行连续 30 分钟采集与热插拔实测，采集 E4 证据（日志与 JSON 指标入库，原始 `.wav`/`.pcm` 不入 Git）。

- **交付物与验收**：`TEST-AUD-001..006` PASS（其中 `TEST-AUD-004` 按 ADR-017 执行：当前硬件适用 Profile V 虚拟节点 10 循环断连重建，要求 10/10 恢复且单次 ≤5 s、旧代隔离违例=0、测试后默认路由还原且无残留测试节点；结果必须注明 `PASS (Profile V per ADR-017)` 与 `Profile U NOT COVERED`）。
- **硬件缺口处理记录**：用户已于 2026-12-25 明确确认**没有 USB 声卡，需修订验收口径**，批准走 ADR 路线，由此立项 ADR-017。P3 不再因缺 USB 硬件阻塞；但物理 USB 热插拔覆盖缺口（Profile U）保持未覆盖状态并在 RK-18 与 P13 Known Issues 中披露，绝不把虚拟节点结果冒充物理 USB PASS。

### P4 ASR Provider（可与 P5 并行）


- **入口条件**：P3 门禁签字通过；确认 ASR 模型权重与推理依赖方案（如需下载，先获用户批准）。
- **关键行动**：
  1. P4.1 在 `native/services/asr/` 构建 sherpa-onnx 流式 ASR 独立服务进程（通过 IPC/本地套接字与 DIIS 通信），主基线候选为 Zipformer zh int8（参考 Chotu ADR-0002 实测 CER clean 13.57% / challenge 32.11%、PSS ~300 MB、RTF ~0.089）。
  2. 构建纪律：规避 CMake 自动拉取静态 onnxruntime 与系统 GCC 12 ABI 冲突的已知坑（使用兼容共享 ORT 或同工具链源码构建，并在构建文档固定方案）。
  3. P4.2 实现 TS 侧 ASR Adapter 与 Provider Registry（`ProviderCapabilities` 如实填写流式、部分结果、语言、location 与资源占用）；用 P2 契约测试套件验证接口一致性。
  4. P4.3–P4.4 准备 `zh-base`（200 条，≥10 说话人）、`zh-num`（50）、`zh-mix`（50）、`zh-proper`（50）清单：优先从本机 Common Voice 语料盘点筛选（核对条数/说话人数/CC0 授权，入库仅 JSON 清单）；不足部分如实登记并经用户批准补取公开评测集子集（绝不抓训练集）。在共同测试集上与至少一个对比候选（优先利用本机已缓存模型，需新下载先报批）及 Mock 对照，实测 CER、RTF 与首字延迟。

- **交付物与验收**：`TEST-ASR-001..009` PASS；CER 如实记录（含挑战集较差结果也不得粉饰）；OQ-12 的 ASR 对比数据入报告。
- **需用户批准/签字**：模型权重/依赖下载批准；P4 Documentation Gate 人工签字。

### P5 TTS Provider（已通过：工单 #56–#68 全部完成，2026-12-26 签字）

- **入口条件**：P3 门禁签字通过；LtVox 引擎与权重路径经 P0 盘点确认可用（无需修改 Chotu 仓库）；自身规格（`docs/20`、`docs/21`、ADR-020）与 spec issue 经项目负责人确认批准。当前状态：2026-12-26 完成 `/grill-with-docs` 质询并切出 `p5/tts-provider` 分支，规格基线已获批准并发布 spec issue [#55](https://github.com/Oshibuki/DIIS-audio-agent/issues/55)（标签 `ready-for-agent`；裁决与偏差见 [lifecycle/P5/04](../lifecycle/P5/04-DEVIATIONS-AND-DECISIONS.md)），13 张垂直切片实施工单 #56–#68 已创建。
- **设计与规范入口**：[ADR-020](../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md)、[docs/20](20-TTS-PROVIDER-DESIGN.md)（TTS Provider 设计）、[docs/21](21-CHINESE-TTS-QUALITY-SPEC.md)（中文 TTS 音质评估规范）。
- **实施工单**：13 张垂直切片 #56–#68（均为 spec issue #55 原生子 issue、原生 blocked-by、`ready-for-agent`）：#56 P5-V1 骨架/Fake 引擎/流式闭环 → #57 P5-V2 段队列/revision/参数校验 → #58 P5-V3 取消与 `-15` → #59 P5-V4 超时/负码/崩溃韧性；#60 P5-V5 LtVox 桥接与真引擎 → #61 P5-V6 重采样与格式协商 → #62 P5-V7 PipeWire 输出与背压/播放驱动 → #63 P5-V8（001/006 E4）、#64 P5-V9（002/004 E4）、#65 P5-V10（007 E4）；#66 P5-V11 评估工具链与盲听包 → #67 P5-V12 人工盲听与音质报告；#68 P5-V13 全量回归与门禁送签（依赖 #59/#63/#64/#65/#67）。
- **关键行动**：
  1. P5.1 在 `native/services/tts-ltvox/` 实现独立进程 `diis-tts-ltvox-service`（每 session 独占 OS 子进程，UDS 控制面 + memfd ring 数据面，复用 ADR-019 IPC 模式；上游经 `LTVOX_UPSTREAM_DIR` 只读引用 pin `811d669`、DIIS 自写 CMake 与自有桥接 TU，不驱动 Chotu 的 `resident_loop`、不改其仓库文件、不复制无 LICENSE 的 kit 源码）。`DIIS_BUILD_LTVOX_TTS` 默认 OFF（CI 跑 `FakeTtsEngine`）。
  2. P5.2–P5.3 实现服务侧 16 kHz→24k/48k 单声道重采样（Provider `output_formats` 协商）、3 固定声线 `voice_id` + `style` 配置（`rate` 仅 `1.0`，偏差 DEC-P5-001）、未提交窗口 revision 替换（全量快照，DEC-P5-003）与 session 级 `cancel()`（桥接取消标志区分 `-15` 正常取消与 `UNAVAILABLE`）。
  3. P5 补齐最小 PipeWire 输出消费者 `pipewire_playback_sink` 与播放驱动（2.0 s 逻辑水位背压 `dropped`=0、`playback_generation` 过滤切换/取消），按修订判据验证 `TEST-TTS-002` 等；按 Q18 口径用**两个独立 OS 进程 LtVox 实例**在段边界切换验证 `TEST-TTS-007`（重叠样本=0）。
  4. 同集离线评估已批准下载的第二真实候选 `vits-melo-tts-zh_en`（MIT，仅离线对比不进实时链路与 007），完成听测与首包延迟实测（E4），盲听 MOS 目标线 ≥3.5（`docs/21`），收口 OQ-12 TTS 侧。

- **交付物与验收**：`TEST-TTS-001..007` PASS（`001/002/005` 按修订后判据，Proposed 首包阈值正式跑分前冻结）；声线配置、格式转换、TTS Test Report 与音质/首包报告齐全；许可证非商业限制写入报告；OQ-12 TTS 侧结论落定。
- **需用户批准/签字**：第二候选 `vits-melo-tts-zh_en` 权重下载**已获批准**（2026-12-26 质询确认）；规格基线**已获批准**（spec issue #55，2026-12-26）；P5 独立门禁人工签字**已通过**（2026-12-26，Documentation Gate 13 项，签字记录见 [lifecycle/P5/05](../lifecycle/P5/05-PHASE-ACCEPTANCE.md)；P6 入口条件满足）。

### P6 AEC 与 Barge-in


- **入口条件**：P4、P5 均已签字通过；AEC 依赖安装授权（见下）；`zh-barge` 插话素材计划获批（真机实录，录音不入库）。
- **关键行动**：
  1. **AEC 依赖授权检查（Q12）**：首选进程内 WebRTC APM 集成进 `audio-worker`，由 Playback Controller 显式喂入播放参考信号以精确对齐 `reference_generation` 与参考缺口。本机目前只有 `libwebrtc-audio-processing-1.so.3` 运行库而无 dev 头文件——**若需 apt 安装 `libwebrtc-audio-processing-dev`（sudo）或下载源码构建，须在 P6 入口单独向你申请批准，P0–P5 绝不提前 sudo 装包或改系统 PipeWire 配置**。若未获批，先用系统已装的 `libpipewire-module-echo-cancel.so` 做对照 POC，评估其收敛状态可观测性是否满足 `AecObservation`（`ADAPTING/CONVERGED/DEGRADED`），数据说话决定最终路线（OQ-07）。
  2. P6.2–P6.4 实现参考信号绑定、`AEC Convergence` 判定、`Reference Gap` 与 `reference_generation` 门控、`Protected Barge-in` 状态机（仅收敛且无缺口、代次匹配、近端人声达到最短时长才允许自动打断；否则强制 `Explicit Stop Only`），并按 ADR-009 实现最小 `stop` 与 Submitted Frontier 回执（区分 `Stop Accepted` 与 `Physical Silence`）。
  3. P6.5 在本机物理 HDA 外放条件下现场实录 `zh-barge`（40 条插话素材）并做外部回采验证；同时补齐 ADR-013 的本地 Web 控制台（`127.0.0.1` + 0600 token）以便实测非语音显式停止。产出误触发率、插话延迟等五项实测指标（OQ-11 冻结初值）。

- **交付物与验收**：`TEST-BRG-001..010` PASS；五项指标有真实实测值；未收敛条件下裸 VAD 误打断=0。
- **需用户批准/签字**：系统 dev 包安装 / 源码下载批准（P6 入口，最终采用预批的源码构建，未用 sudo dev 包）；PipeWire 配置改动批准（仅 POC 运行期临时加载并还原）；现场外放录音时间窗口确认（负责人 2026-12-27 裁决不便实录，改软件仿真 DEC-P6-013）；**P6 Documentation Gate 人工签字已通过（2026-12-27，APPROVED，签字记录见 [lifecycle/P6/05](../lifecycle/P6/05-PHASE-ACCEPTANCE.md)；E4 设备项保持 BLOCKED/PLANNED 并如实披露，E3 仿真作补充证据）**。

### P7 Playback 与 Delivery


- **入口条件**：P6 门禁签字通过（已满足：2026-12-27 P6 签字通过）。
- **关键行动**：
  1. P7.1–P7.3 扩展完整 Playback 事务：Staging Buffer、Submitted Frontier、唯一 Playback Lease 持有者排他控制与代次隔离（按 ADR-009 在 P6 最小 stop 基础上扩展）。
  2. P7.4 实现 Delivery Ledger：按段落/播放事务跟踪并首次结算幂等定案（HEARD / UNCERTAIN / UNHEARD），不确定裕量保守计入 UNCERTAIN，防止把扬声器余音或丢帧高估为 HEARD。
  3. 运行属性测试（任意打断/重启/乱序事件序列下 Ledger 状态机一致性）与目标设备外放回采核对（HEARD 不高估），更新对话历史只保留实际交付内容的验证用例。

- **交付物与验收**：`TEST-DLV-001..006` PASS。
- **需用户批准/签字**：P7 Documentation Gate 人工签字。

### P8 Conversation Orchestrator


- **入口条件**：P7 门禁签字通过；**用户在配置中手动指定 Magpie `model`**（代码无默认值，缺失拒启）。
- **关键行动**：
  1. P8.1–P8.3 实现 Turn Lifecycle（会话为多个 Turn 的容器）、上下文管理与摘要（**只把 Delivery Ledger 判定实际交付的文本纳入对话上下文**）、取消级联（打断只级联当前 Turn 的 TTS/LLM，不误伤无关任务）与错误处理。
  2. P8.4 在 `src/llm/` 实现通用 OpenAI 兼容流式 HTTP/SSE `LLMProvider` Adapter：默认 `base_url` 配 `http://127.0.0.1:3425/v1`；`location: "cloud"`、`needs_network: true`；凭证只从 Secret Service 或 0600 文件引用读取；取消通过 `AbortSignal` 断开 SSE 并实测首 token 延迟与取消响应时间；`tool_calling` 未实测可靠前标 `unknown`/`no`（Registry 只认 `yes`）。不启动 Lemonade。
  3. 跑通完整中文语音级联端到端实测（本地 ASR + Magpie LLM + 本地 TTS），测量各段延迟；为 P10 切换/降级测试准备**两个由用户手动指定的模型配置**（作为两个不同 `provider_id`/`instance_id`/`epoch` 的独立 `LLMProvider` 实例），测试阶段不在未经批准时预跑消耗配额的对比。

- **交付物与验收**：`TEST-CON-006`、`TEST-CON-009` 与端到端级联用例 PASS；中文端到端对话实测报告。
- **需用户批准/签字**：提供 Magpie `model` 名称（及若需变更 `base_url` 或凭证）；文本上云边界复核（显式选 Magpie 即授权文本发上游，`allow_cloud_audio: false` 不变）；P8 Documentation Gate 人工签字。

### P9 Gemini Live Adapter（可选支线，允许 BLOCKED）


- **入口条件**：P8 门禁签字通过；ADR-007 终裁；用户决定并提供 Gemini API Key、地区网络可用性与音频上传授权（P9 必查项 OQ-04/05/06）。
- **关键行动**：
  1. **入口终裁 ADR-007**：核对官方最新 Live API 文档（BidiGenerateContent WebSocket 与 Interactions API 差异、resumption handle 有效期与配额实际行为）后把 ADR-007 定稿为 Accepted/Rejected/修订，并把接口快照与来源（E1）记入报告。
  2. P9.2–P9.4 实现独立的 `RealtimeSpeechProvider` 适配器（**严禁继承或复用为 ASR/TTS 组合**）、双向音频流映射、打断/工具调用（经 Agent Gateway 权限检查）与 Session Recovery、空闲关闭后按需重连延迟实测（OQ-13，对比静音保活费用）。
  3. 非云端部分用录制帧回放跑自动化测试；若用户提供 Key 与授权则做经授权的真实 API 实测；若缺少 Key/网络/授权，真实 API 用例如实标 `BLOCKED` 并附原因证据（P0 已确认当前环境未配 Gemini Key，P0 将复核）。

- **交付物与验收**：`TEST-LIVE-001..009` PASS **或如实 BLOCKED**（附完整证据与偏差记录）；Gemini POC Report 与 ADR-007 终裁状态。
- **需用户批准/签字**：是否提供 Key 与音频上传授权；若 BLOCKED，明确批准「P10 以 Mock 进行并记录书面偏差」（这是 P10 入口的强制条件）；P9 门禁签字。

### P10 Provider Switching


- **入口条件**：P9 通过或 P9 BLOCKED 且获用户书面批准以 Mock 进行并记偏差；用户手动指定两个测试用 Magpie 模型名（ADR-014）。
- **关键行动**：
  1. P10.1–P10.2 实现 Switching Manager 与 Fallback Policy：Turn 边界切换规则、切换 epoch 递增、旧 epoch 迟到事件隔离丢弃；故障注入（ASR/TTS/LLM 超时、断流、进程崩溃、Agent 无关事件洪峰）验证本地→云端降级**必须显式 `allow_cloud_upload` 授权**（默认配置下 Magpie 是用户显式选择的主 LLM，自动切去其他云端模型仍须单独授权）。
  2. P10.3–P10.4 实现回滚（Rollback）与上下文迁移（Context Migration，仅迁移已交付内容对应的上下文），在真实切换（两个手动指定的 Magpie 模型实例 + 本地 ASR/TTS 实例）与必要的 Mock 故障注入下测试切换瞬间无双重播放（Playback Lease 排他保证）。

- **交付物与验收**：`TEST-SW-001..008` PASS；切换时无双重播放实测。
- **需用户批准/签字**：若 P9 为 BLOCKED，签署 P9→P10 偏差批准；手动指定 P10 模型对；P10 Documentation Gate 人工签字。

### P11 Agent Gateway


- **入口条件**：P10 门禁签字通过；**P11 入口报批安装 pin 版本 `@agentclientprotocol/claude-agent-acp`（`claude-agent-acp`）npm 包**（Codex 的 `codex-acp` 本机已具备，CodeBuddy 本机已具备）。
- **关键行动**：
  1. P11.1 先实现 Mock Agent 接入统一 `AgentBackendPort`，跑通后台任务状态机、idempotency_key（`(session_id, turn_id, 规范化指令哈希)`）、epoch 权限与超时。
  2. P11.2 实现**通用 ACP v1 stdio JSON-RPC 客户端 Adapter**（`src/agent/`）：stdio 帧解析、initialize 能力与版本协商、`session/new`、`session/prompt`/`session/update`、`tool_call` 有界映射、`session/cancel` 与迟到 update 容忍、子进程组回收；不在 `src/` 核心硬编码厂商 SDK。
  3. 实现可移植路径解析器与 **Agent Profile** 加载器：支持相对路径（相对配置文件目录）、`~`/`${HOME}`/`${DIIS_ROOT}` 展开与 `search_path` 裸名查找，统一 `realpath` + `X_OK` 校验后 `shell: false` 启动；拒绝任何含硬编码 `/home/<具体用户名>` 的配置模板。
  4. P11.3 配置并实测预置 Profile：Codex（`codex-acp`）、Claude Code（`claude-agent-acp`）两个真实后端执行 `TEST-AGT-001..009` 的「Mock 后真实」验收；CodeBuddy（`codebuddy --acp`）做真实冒烟；交付 OpenCode/Gemini CLI/Qwen/Kimi 配置模板（未实测不标 PASS）。Agent `model` 无默认值，显式指定经 `session/set_config_option` 或 modes 设置、不支持则报错。所有 Agent 子进程环境变量白名单化，不依赖调用方临时 PATH 或 `npx` 在线拉包。
  5. P11.4 权限与非语音审批：实现 DIIS Permission System 与 ACP `session/request_permission` 映射，接入 ADR-013 回环 Web 控制台审批视图与 CLI（共用 `agent.approval_decision`）。DIIS **只回 `allow_once`/`reject_once`**、无 `allow_once` 回 `cancelled`、超时 fail-closed 拒绝、绝不回 `allow_always`/`reject_always`；验证语音插话/播放停止绝不取消 Agent 任务（`TEST-AGT-001` 等）。完成 `TEST-SEC-001..004`（含 `TEST-SEC-002` 按 ADR-015 的 Profile A/Profile B 双 profile 执行）与 `TEST-SEC-004` 提示注入防护测试。

- **交付物与验收**：`TEST-AGT-001..009` 与 `TEST-SEC-001..004` 全部 PASS。
- **受阻处理与批准点**：若 `claude-agent-acp` 安装或鉴权受阻，对应真实测试如实标 `BLOCKED` 并附证据、立即停下报告用户；进入 P12 必须由用户在 `lifecycle/P11/04-DEVIATIONS-AND-DECISIONS.md` 书面批准偏差（否则 P11 门禁不通过）。原生 Claude Agent SDK / Codex `app-server` 直写客户端仅在实测证明 ACP 桥接语义缺失、且另提偏差 ADR 获批后才启用。P11 Documentation Gate 人工签字。

### P12 性能和稳定性


- **入口条件**：P11 门禁通过（或带用户书面批准偏差）。
- **关键行动**：
  1. P12.1 分别采集 `voice-runtime` 与 `audio-worker` 的 PSS 并核对两者合计 ≤350 MB（模型服务、Magpie、Agent 进程单独列表统计，不混入 350 MB 口径也不隐瞒整机内存占用）。
  2. P12.2 测量端到端延迟分解（首字/首包、打断停止前沿回执、物理静音观测裕量）并与 OQ-11 冻结阈值对照。
  3. P12.3 执行压力与 30/60 分钟 Soak（连续多轮对话、后台 Agent 长任务并存、事件洪峰与有界队列背压），检查 fd/内存泄漏、悬挂播放事务与 Ledger 一致性。
  4. P12.4 故障恢复演练：杀各子进程（audio-worker、ASR、TTS、LLM 网关连接中断、Agent 子进程）观察降级、Ledger 结算与自动恢复无悬挂事务。

- **交付物与验收**：`TEST-RES-001..007` PASS；RSS/PSS、CPU、Latency、Stress、Soak 与故障恢复报告齐全。
- **需用户批准/签字**：P12 Documentation Gate 人工签字（超预算不得调阈值偷过，须优化或提 ADR 修订）。

### P13 发布验收


- **入口条件**：P12 门禁签字通过。
- **关键行动**：
  1. P13.1 在目标设备执行全量回归（所有适用自动化 + E4 设备测试），逐项核对 `traceability/REQUIREMENT-TRACEABILITY.md` 的需求—实现—测试—Evidence 链，确保需求矩阵无空 Evidence（允许存在的 BLOCKED/偏差均有用户书面批准且不在未批准发布阻断项内）。
  2. P13.2 编写部署手册、运维手册与用户手册（重点写清跨用户安装时的路径相对/变量配置、Magpie `model` 手动指定方法、非语音 Web/CLI 停止与审批入口使用、`127.0.0.1` 绑定与 token 保护）。
  3. P13.3 编写 Known Issues 与 Release Notes，显著标注：**非商业研究范围**（AISHELL-3 CC BY-NC-ND 4.0 与 kit 无 LICENSE 约束）、默认 LLM 为云端 Magpie 上游（文本上云、音频不上传）与断网限制、Gemini Live 实测状态、未插 USB 声卡等未覆盖硬件项。
  4. P13.4 汇总最终验收报告，更新全部生命周期文档与 `CHANGELOG.md`。

- **交付物与验收**：所有发布阻断用例 PASS；需求矩阵无空 Evidence；Documentation Gate 13 项全部满足。
- **需用户批准/签字**：最终发布验收人工签字；是否 `git tag`、是否 push 到 GitHub（push 必须单独批准）。

## 6. 跨阶段外部资源与授权清单


| 事项 | 最早需要阶段 | 当前存量/现状（P0 已复核，2026-12-25） | 需要用户提供的批准或输入 | 未获批时的处理 |
|---|---|---|---|---|
| 基线本地 commit 与 14 个 GitHub Issues | 立即（P0 前） | 已完成：本地基线 commit `35f6afa`（未 push），GitHub Issues #1–#14 已建并配置原生 blocked-by（映射见附录） | 人工签字 P0 后做 P0 本地 commit 并关闭 #1 | 未签字前保持未提交、Issue 保持 OPEN |
| USB 声卡 | P3 `TEST-AUD-004`（Profile U 物理覆盖）与 P6 耳机增量 | 用户已确认**没有 USB 声卡**（P0 `lsusb` 亦证实仅内置 SN6140 Analog），RK-18 保持 Open 追踪物理覆盖缺口 | 已批准走 ADR-017 口径修订路线；若未来获得 USB 声卡可补跑 Profile U | 当前按 ADR-017 Profile V 验收（判据随 P1 门禁签字生效），Evidence 强制注明 Profile U 未覆盖并在 P13 Known Issues 披露 |
| Zipformer zh int8 权重与 ORT 兼容库 | P4 | P0 查实：原 14M 基线权重与 `/tmp/g2` sherpa 构建已随 tmpfs 重启清空；**本机持久盘有完整流式双语 Zipformer `bilingual-zh-en-int8`（int8 三件套+tokens.txt）**与 sherpa 1.13.8 预编译 `.so`（含配套 ORT），但**本机无 sherpa 头文件**（RK-14） | P4 入口批准补齐同版本 sherpa 官方头文件（或固定版本源码构建共享 ORT）；如需复现 14M 基线另行批准下载到持久目录（禁 `/tmp`） | 未批准补头文件则 P4 无法编译链接 sherpa 原生模块（可用 Python 绑定作为临时验证但仍须报批）；未下载 14M 时直接以本地双语 Zipformer 与本地其他候选对比，不阻塞架构验证 |
| ASR 第二对比候选 | P4 | 本机持久盘已有 SenseVoice int8、Paraformer-zh int8（及标点模型）与 Parakeet 0.6B；另有 HF 缓存 `faster-whisper-small` 等 | 优先复用本地已有模型（核对各自模型卡许可）；如需下载新流式候选须报批 | 记录未测候选原因，如实给出已测候选对比 |
| LtVox 权重与构建依赖 | P5 | P0 核实：LtVox 上游源码在独立目录 `ltvox-esp32c3`（commit `811d669`，Apache-2.0），三个模型 blob 与三个 `.spk` **全部存在且已记录 SHA-256**；但 kit 封装忽略 `request_id` 且共享全局 arena（RK-13），须用 DIIS 自有桥接 TU 独立进程编译，不改 Chotu 仓库 | 批准在 DIIS 仓库内为本机编译独立 TTS 服务（源码只读引用 LtVox 上游目录，不复制 kit 源码）；配置写可移植路径 | LtVox 权重已齐无需下载；若改引其他路径缺失须下载时另行报批 |
| 用户授权的 Genshin 中文训练语料 | P4（领域微调/`zh-proper` 真人补充评测）及 P5+（可训练 TTS 候选微调） | P0 只读核实：`/home/chjlxxc/Music/Genshin7.0_CN/中文 - Chinese` 有 **193,353 对 wav+lab（约 91.0 GiB，48kHz 为主、约 1% 立体声）**，位于 `/home` 持久盘（258 GB 可用）；约 8.7% 抽样文本含 `{NICKNAME}` 等脚本占位符须清洗；商业版权与配音人格权限定仅本机非商业研究 | 用户已于 2026-12-25 明确授权可用于训练（本地非商业范围）。后续开展具体训练任务前另报训练方案（模型、算力/显存预算、输出检查点本机路径） | 未经具体训练方案确认前不自动启动训练；严禁上传云端、严禁入 git 或公开分发衍生权重；仅用清洗后无变量文本子集 |
| 第二 TTS 候选权重（选型对比） | P5 | 已选定 `vits-melo-tts-zh_en`（sherpa-onnx 官方包，MIT，约 159.5 MiB，无需 `espeak-ng-data`）；原 HF 缓存 Qwen3-TTS-GGUF 仅有引用指针非完整权重 | **下载已获用户批准**（2026-12-26 质询），解压到仓库外持久目录 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/models/tts/`；`TEST-TTS-007` 用两独立 LtVox OS 实例过 E4 | 第二候选仅做离线同集评估（不进实时链路/007），CER 与盲听对比口径见 `docs/21` |
| WebRTC APM dev 头文件 / PipeWire 配置 | P6 入口 | P0 复核：只有 `.so.3` 运行库与 PipeWire `echo-cancel` 模块，无 C++ dev 头文件（PipeWire/ALSA/Pulse dev 均已装） | 批准 `sudo` 安装 dev 包或源码构建；或批准调整 PipeWire 配置 | 未批准不 sudo；先用 PipeWire 模块对照 POC 并按 OQ-07 数据裁决 |
| Magpie `model` 手动指定 | P8（P10 需两个） | 设计评审时曾观测到运行（11 个模型如 `api/deepseek-flash`）；但 **P0 采集时（2026-12-25）`127.0.0.1:3425` 未监听、无 magpie 进程、连接拒绝**，模型清单未能在线快照（RK-15） | 你在 P8/P11 实测前启动 Magpie 网关，并在配置中手动填写 `model`（及必要时的 0600 凭证引用） | 网关未启动时 DIIS 连接失败并明确报错；未配置 `model` 时 DIIS 按设计拒启 |
| Gemini API Key / 地区网络 / 上传授权 | P9 | P0 复核环境变量名（不读值）：**未见 Gemini/Google/OpenAI Key 变量** | 决定是否提供 Key 与云端音频上传授权 | 无授权则真实 API 标 BLOCKED；批准以 Mock 进 P10 并记偏差 |
| `claude-agent-acp` npm 包与鉴权 | P11 入口 | 未安装；`codex-acp`、CodeBuddy、Claude 二进制均已在本机 | 批准 npm 安装 pin 版本包并确认 Claude 登录态可用 | 真实测试标 BLOCKED 停下报告；进 P12 须书面偏差批准 |

## 7. 工程治理、证据链与 Git / GitHub Issues 规则


1. **文档生成脚本纪律**：`scripts/bootstrap/generate.py` 是一次性骨架生成器，**任何阶段禁止重跑**（除非显式加 `--force-bootstrap-overwrite` 重建空骨架，正式开发严禁使用）。`docs/10`、`docs/11`、`tests/acceptance-test-matrix.md` 与 `lifecycle/` 一律直接手改维护。
2. **文档格式化与校验**：新增或修改文档后运行：
   - `.venv/bin/python scripts/finalize.py`（注意：它只为**尚无版本头的新文件**插入版本头与目录，并重建 `docs/00-DOCUMENT-INDEX.md` 与 `traceability/DOCUMENT-TRACEABILITY.md`；**已存在文件的 `**目录**` 行若增删了 `##` 标题需手工同步**）；
   - `.venv/bin/python scripts/validate.py`（必须 `TOTAL_FAIL 0`；覆盖 Schema 元校验、示例校验、Markdown 链接/围栏/头部、Test ID 存在性与需求追溯）；
   - 代码阶段另跑 `npx tsc -p .` 与项目测试命令。
   若以后改 `_data.py` 中的测试名称，不要改动 Test ID 本身；`scripts/validate.py` 以 `_data.py` 的 Test ID 为权威集合。
3. **阶段生命周期 00–06 填写节奏**：
   - 阶段开始：更新 `00-PHASE-PLAN.md`（执行者、任务拆解、关联 ADR/测试）与 `01-INPUT-AND-DEPENDENCIES.md`（核对前置阶段签字与输入证据 ID）。
   - 实施中：实时追加 `02-IMPLEMENTATION-LOG.md`；任何架构/口径偏差或临时决定写入 `04-DEVIATIONS-AND-DECISIONS.md`（未记录偏差视为违规）。
   - 验收时：填 `03-TEST-REPORT.md`（每个 Test ID 标 PASS/FAIL/BLOCKED/NOT RUN 并填真实 Evidence ID，严禁无证据写 PASS），同步 `docs/11` 对应测试的结果状态与 Evidence ID、`tests/acceptance-test-matrix.md`；填 `05-PHASE-ACCEPTANCE.md`（13 项 Documentation Gate 自检 + 人工签字栏）与 `06-NEXT-PHASE-HANDOFF.md`（给下一阶段的接口/配置/已知坑说明）。
   - 收尾：更新 `docs/10` 对应阶段状态、`traceability/REQUIREMENT-TRACEABILITY.md` 的 Evidence 列与 `docs/13` 的 Evidence Ledger / Open Questions，并**同步全部状态镜像文件**（`README.md`、`docs/14`、`AGENTS.md`、`docs/10` 的「当前阶段状态：」规范行逐字一致，清除过期措辞；见 `docs/15`「阶段状态同步」），再跑 `finalize.py` 与 `validate.py`。**人工签字通过前，下一阶段不得开工**；签字后在阶段内或合并到下一阶段启动提交中做本地 commit。
4. **Documentation Gate 13 项标准清单**（来自 [docs/15 Documentation Gate](15-DOCUMENT-LIFECYCLE-MANAGEMENT.md)，`lifecycle/PHASE-GATES.md` 同步）：交付文件齐全、必填字段无缺失、接口与代码一致、Test ID 真实存在、测试状态有证据、无未记录的架构变化、技术资料未过期、文档链接有效、Roadmap 已更新、下阶段 Handoff 完成、阶段状态同步（`phase-status-sync` / `no-stale-status-phrases`）、证据台账与证据记录一致（`evidence-ledger-covers-records` / `evidence-references-exist`）、无硬编码用户家目录路径（`no-hardcoded-user-home-paths`）；第 11、12、13 项由 `validate.py` 强制。
5. **Evidence 规范**：等级为 E0 假设 / E1 官方声明 / E2 源码静态 / E3 自动化测试 / E4 目标设备实测。证据记录按 `templates/EVIDENCE-RECORD-TEMPLATE.md` 或现有 `EV-<域>-NNN.md` 表格格式写入 `evidence/<分类>/`，并在 `docs/13` 的 `## Evidence Ledger` 表登记 Evidence ID、阶段、对应项、等级、摘要与相对链接。录音/PCM 文件遵守 `.gitignore` 的 `*.wav`/`*.pcm` 不入库（只提交测试脚本、配置与 JSON 指标/转写文本）。
6. **测试集来源（Q13）**：`zh-base`/`zh-num`/`zh-mix`/`zh-proper` 优先从本机 Common Voice zh-CN 筛选并核对 CC0；`zh-barge`（40 条插话）与 P6/P7 外放回采**必须在 P4/P6 阶段本机物理 HDA 现场实录**（P0 禁录音）。
7. **Git 提交策略（Q21）**：仅做**本地 `git commit`** 形成可追溯里程碑（初始基线一次、每阶段门禁签字通过后一次）；任何 `git push` 都必须先单独征得你同意。
8. **GitHub Issues 策略（Q8、Q21）**：在 `Oshibuki/DIIS-audio-agent` 创建 14 个阶段 issue（`[P00]`–`[P13]`），正文写明目标、前置依赖（含 P4/P5 并行关系）、WBS、验收测试 ID 与仓库内 `lifecycle/Pxx/` 相对路径（因不 push 代码，issue 正文不写指向未推送网页的 blob 链接）；编号映射回填本文附录，并用 GitHub 原生 sub-issue / blocked-by（若 gh 支持）补充依赖。Issues 只在阶段门禁人工签字通过后关闭，权威状态始终以仓库文件为准。

## 8. 风险与回退预案汇总


| 风险编号/来源 | 触发场景 | 预案与回退边界 |
|---|---|---|
| RK-01 / AEC 不达标 | 扬声器外放回声消除不收敛或误触发超标 | 立即回落 `Explicit Stop Only`（仅非语音 Web/CLI 停止），绝不放宽裸 VAD 打断；P6 POC 数据决定 PipeWire 模块 vs 进程内 APM |
| USB 物理热插拔未实测（硬件缺失已确认） | 本机无 USB 声卡（用户已确认） | 采用 ADR-017 Profile V 替代验收并显式披露 Profile U 未覆盖；禁止伪造物理 USB PASS |
| ORT ABI 冲突 | P4 构建 sherpa-onnx 自动拉静态 ORT 与 GCC 12 崩溃 | 固定使用共享 ORT 或同 GCC 工具链源码构建，P0 提前盘点系统 ORT 版本 |
| RK-03 / 350 MB PSS 超预算 | Node + AEC 内存超 350 MB | P2/P3 早期实测 PSS 趋势；减 TS 堆/缓冲，不降测试采样率偷过；确需调整预算须提 ADR |
| RK-04 / 许可证 | 把 LtVox/Zipformer 用于商业交付 | 坚守非商业研究定位（ADR-010）；P0 许可证报告逐项列明 AISHELL-3 CC BY-NC-ND 4.0 与 kit 无 LICENSE 风险 |
| RK-09 / Magpie 故障或断网 | Magpie 上游超时、断网或返回异常 | LLM 如实报错并结束当前 Turn（TTS 播报本地错误提示或静默），绝不静默切到其他云模型；自动降级须用户显式 `allow_cloud_upload` |
| P9 BLOCKED 蔓延 | 无 Gemini Key/网络导致 P9 阻塞主链 | 按 ADR-010 预先批准的机制：完成非云端帧回放 + Adapter 代码，真实用例 BLOCKED，经用户批准以 Mock 进 P10 并记偏差 |
| RK-10 / ACP 桥接语义缺失 | `claude-agent-acp` 或 `codex-acp` 权限/取消行为与 DIIS 契约冲突 | 先在 DIIS ACP Adapter 侧加防护（只回 once、超时拒绝、进程组超时强杀）；仍不满足则提偏差 ADR 启用原生 SDK/app-server 兜底；安装受阻则 BLOCKED 停报 |

## 9. 确认后的立即行动顺序（本轮最终确认后执行）


1. **创建 GitHub Issues**：在 `Oshibuki/DIIS-audio-agent` 创建 P00–P13 共 14 个阶段 issue（正文使用仓库内相对路径与依赖说明），把返回的编号与链接回填到本文「附录：GitHub Issue 映射」并视需要使用原生 sub-issue/依赖接口。
2. **校验与基线本地提交**：运行 `finalize.py` 与 `validate.py` 确认 `TOTAL_FAIL 0`，将当前设计评审与文档治理的全部改动做一次**本地 `git commit`**（不 push，提交说明概述 ADR-010–016 与行动纲要）。
3. **立即执行 P0 只读调查**：严格按本文 P0 节与 `prompts/PHASE-0-READONLY-AUDIT.md` 执行——外部仓库与系统配置全程只读、不录音、不 sudo、不下载；六份报告写入 `evidence/p0/` 并逐条附证据命令摘要，填写 `lifecycle/P0/00–06`，更新 `docs/13` Evidence Ledger、OQ-01/OQ-02 与 `docs/10` 状态。
4. **停在 P0 门禁等你签字**：跑通 `finalize.py` + `validate.py`，完成 Documentation Gate 自检与 `05-PHASE-ACCEPTANCE.md` 后**停止执行**，向你汇报 P0 关键发现（USB 声卡、模型权重存量、许可证、OQ-01/02 结论）并等待你签字决定是否进入 P1。

## 附录：GitHub Issue 映射

| 阶段 | Issue 编号 | 链接 | 状态 |
|---|---|---|---|
| P00 | #1 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/1](https://github.com/Oshibuki/DIIS-audio-agent/issues/1) | 已批准通过（2026-12-25 人工签字；本地 commit 后关闭，未 push） |
| P01 | #2 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/2](https://github.com/Oshibuki/DIIS-audio-agent/issues/2) | 已批准通过（2026-12-25 人工签字；本地 commit 并 push 后关闭） |
| P02 | #3 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/3](https://github.com/Oshibuki/DIIS-audio-agent/issues/3) | 已批准通过（2026-12-25 人工签字；本地 commit 并 push 后关闭） |
| P03 | #4 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/4](https://github.com/Oshibuki/DIIS-audio-agent/issues/4) | 已批准通过（2026-12-25 人工签字，PR #29 合并至 `main` 后关闭；总跟踪 issue #17 一并关闭） |
| P04 | #5 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/5](https://github.com/Oshibuki/DIIS-audio-agent/issues/5) | P4 已通过（2026-12-26 人工签字；spec #41；纵向切片 #42–#53 全部完成，沙箱泳道 A/C + 目标机泳道 B） |
| P05 | #6 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/6](https://github.com/Oshibuki/DIIS-audio-agent/issues/6) | P5 已通过（2026-12-26 人工签字；spec #55；纵向切片 #56–#68 全部完成，E4 目标机泳道 + E3 沙箱泳道 + 人工盲听口径；`p5/tts-provider` 推送，合并 `main` 走 PR；#6 与 #55 随签字关闭） |
| P06 | #7 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/7](https://github.com/Oshibuki/DIIS-audio-agent/issues/7) | P6 已通过（2026-12-27 人工签字 APPROVED；spec #69；纵向切片 #70–#80 全部完成；E3 `TEST-BRG-004/005/006` PASS、E4 项按 DEC-P6-013 保持 BLOCKED/PLANNED 并以 E3 仿真补充证据；`p6/aec-bargein` 已推送，合并 `main` 走 PR；#7 与 #69 随签字关闭） |
| P07 | #8 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/8](https://github.com/Oshibuki/DIIS-audio-agent/issues/8) | OPEN（未开始） |
| P08 | #9 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/9](https://github.com/Oshibuki/DIIS-audio-agent/issues/9) | OPEN（未开始） |
| P09 | #10 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/10](https://github.com/Oshibuki/DIIS-audio-agent/issues/10) | OPEN（未开始） |
| P10 | #11 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/11](https://github.com/Oshibuki/DIIS-audio-agent/issues/11) | OPEN（未开始） |
| P11 | #12 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/12](https://github.com/Oshibuki/DIIS-audio-agent/issues/12) | OPEN（未开始） |
| P12 | #13 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/13](https://github.com/Oshibuki/DIIS-audio-agent/issues/13) | OPEN（未开始） |
| P13 | #14 | [https://github.com/Oshibuki/DIIS-audio-agent/issues/14](https://github.com/Oshibuki/DIIS-audio-agent/issues/14) | OPEN（未开始） |
