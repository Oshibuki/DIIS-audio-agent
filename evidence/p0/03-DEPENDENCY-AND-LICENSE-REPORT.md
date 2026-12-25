# P0 依赖与许可证报告

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[开发依赖与头文件对照](#开发依赖与头文件对照) · [系统库许可证核验](#系统库许可证核验) · [语音引擎与 Chotu 代码许可证](#语音引擎与-chotu-代码许可证) · [模型权重、训练语料与测试语料许可证风险](#模型权重训练语料与测试语料许可证风险) · [用户授权补充语料：Genshin 中文语音数据集（训练用途）](#用户授权补充语料genshin-中文语音数据集训练用途) · [非商业研究范围声明核验结论](#非商业研究范围声明核验结论) · [需后续阶段申请批准的依赖动作汇总](#需后续阶段申请批准的依赖动作汇总)


本报告盘点目标机 C/C++/Node 构建依赖的「运行库 vs 开发头文件」可用性、逐项许可证核验结果，以及模型权重训练语料授权风险。用途限定遵循 ADR-010 与用户在 Round 1/3/4 的共识：**非商业个人研究项目，不作商业交付或闭源商业分发**。

## 开发依赖与头文件对照


证据来源：E4，[raw/headers-check.txt](raw/headers-check.txt)、[raw/dpkg-audio-pkgs.txt](raw/dpkg-audio-pkgs.txt)、[raw/ldconfig-audio-ai.txt](raw/ldconfig-audio-ai.txt)、[raw/toolchains.txt](raw/toolchains.txt)、[raw/kit-build-and-model-details.txt](raw/kit-build-and-model-details.txt)。

| 依赖 | 已装包与版本 | 运行时 `.so` | 开发头文件 / pkg-config | P0 状态结论 |
|---|---|---|---|---|
| PipeWire / SPA | `libpipewire-0.3-dev` 1.6.4-1deepin38 | 有 | 有 `/usr/include/pipewire-0.3`、`/usr/include/spa-0.2`，`pkg-config libpipewire-0.3` = 1.6.4 | **就绪**，P3 可直接开发 PipeWire 原生客户端；`libpipewire-module-echo-cancel.so` 也已随包安装在 `/usr/lib/x86_64-linux-gnu/pipewire-0.3/` |
| ALSA | `libasound2-dev` 1.2.15.3-1deepin7 | 有 | 有 `/usr/include/alsa`，`pkg-config alsa` = 1.2.15.3 | **就绪**（可用于显式设备对照与底层参数核验） |
| PulseAudio 兼容客户端 | `libpulse` / `libpulse-simple` 运行与开发库 | 有 | `pkg-config libpulse libpulse-simple` = 17.0 | **就绪**（kit `build_audio_loopback.sh` 所需三个 pkg-config 均满足） |
| WebRTC Audio Processing (APM) | 仅 `libwebrtc-audio-processing-1-3` 1.3-3 | 有 `libwebrtc-audio-processing-1.so.3` | **无**头文件（`/usr/include/webrtc-audio-processing-1` 与 `webrtc` 均不存在），pkg-config 找不到 | **缺 dev 头文件**。按 Q12 与 docs/16 外部授权表，P6 入口若需进程内 WebRTC APM，须单独报批 apt 安装 dev 包或源码构建；P0–P5 不装 |
| sherpa-onnx | Flutter pub-cache 预编译包 1.13.8（非系统 dpkg） | 有 `libsherpa-onnx-c-api.so`、`libsherpa-onnx-cxx-api.so`（在 `~/.pub-cache/.../linux/x64/`） | **本机未找到任何 sherpa C/C++ 头文件**（`c-api.h` 搜索为空） | **库在、头文件缺**。P4 入口需从官方渠道补齐同版本头文件（或报批下载/源码构建），不得手工猜写结构体布局 |
| ONNX Runtime（系统） | `libonnxruntime1.21` 1.21.0+dfsg-3deepin4（`libonnxruntime-providers` 同版本） | 有 `libonnxruntime.so.1.21.0` 等 | **无**头文件与 pkg-config（`libonnxruntime-dev` 未安装） | 仅运行时；DIIS 若直接用 ORT C API 需头文件（sherpa 已封装 ASR/VAD/KWS，优先经 sherpa 接入） |
| ONNX Runtime（sherpa 随附） | sherpa_onnx_linux 1.13.8 包内 `libonnxruntime.so` | 有（27,026,609 B，与 `libsherpa-onnx-c-api.so` 同目录 `$ORIGIN`） | 无 | 与该版 sherpa 配套自洽，优先随 sherpa 一起使用，禁止与其他版本 ORT 混进程 |
| libsndfile | `libsndfile1` 1.2.2-4deepin1 | 有 `libsndfile.so.1` | **无** `sndfile.h` / pkg-config | P0 非必需；DIIS 测试 WAV 读写可用简单自写 RIFF 头解析或 Python 标准库 `wave` 生成 fixture，避免为非核心依赖申请 sudo |
| Opus | `libopus0` 1.5.2-2 | 有 `libopus.so.0` | **无** `/usr/include/opus` / pkg-config | DIIS 内部 PCM16 帧优先不经 Opus；Gemini Live 走网络 PCM，非阻塞项 |
| Node / TypeScript | Node v22.12.0（WorkBuddy 托管路径）；仓库 `node_modules` 已存在（含 typescript、jsonschema 相关 Python 校验链） | — | `tsc` 契约冒烟此前已通过（见 EV-CON-001） | 可用；注意 Node 二进制在非交互 shell 默认 PATH 中可能需通过 ADR-016 `search_path` 找到 |
| C++ 构建链 | `g++` 12.3.0、`cmake` 3.31.4、`ninja` 1.12.1、`pkg-config` 2.5.1 | — | 齐全 | 满足 C++20 `audio-worker` 构建要求 |

## 系统库许可证核验


依据：直接读取 `/usr/share/doc/<pkg>/copyright` 首部及 License 字段（E4，[raw/system-copyrights.txt](raw/system-copyrights.txt)），以及各包随附 LICENSE 文件。

| 软件 / 包 | 核验到的许可证 | 证据等级与出处 | 合规说明 |
|---|---|---|---|
| PipeWire / `libpipewire-0.3` | Debian copyright 主许可证为 Expat（MIT 同型许可证） | E4：`/usr/share/doc/pipewire/copyright`、`/usr/share/doc/libpipewire-0.3-0/copyright`（[raw/system-copyrights.txt](raw/system-copyrights.txt)） | 动态链接无 copyleft 障碍，保留版权声明即可 |
| ALSA `libasound2` | LGPL-2.1+ | E4：`/usr/share/doc/libasound2/copyright` | 动态链接合规；不要静态闭源改库 |
| `wireplumber` | 含 Expat 与 GPL-2+ 文件（工具脚本/部分组件） | E4：`/usr/share/doc/wireplumber/copyright` | DIIS 作为独立客户端通过 PipeWire 协议与 WirePlumber 会话交互，**不链接、不复制** WirePlumber GPL 组件源码，避免 copyleft 传导 |
| WebRTC Audio Processing `libwebrtc-audio-processing-1-3` | BSD-2-Clause、BSD-3-Clause、Custom-FFT、FFTPACK 等宽松许可证 | E4：`/usr/share/doc/libwebrtc-audio-processing-1-3/copyright` | 宽松许可证，动态链接或源码集成均需保留版权头与许可证文本 |
| ONNX Runtime `libonnxruntime1.21` | 主为 MIT（Debian copyright 中映射为 Expat），第三方包含 Apache-2.0、BSD-2/3-clause、MPL-2.0、public-domain | E4：`/usr/share/doc/libonnxruntime1.21/copyright`（提取 License 字段含 Apache-2.0、BSD、Expat、MPL-2.0） | 宽松许可证组合；分发时需附第三方 NOTICE（本项目非商业内部研究不分发二进制） |
| libsherpa-onnx（Flutter 预编译包） | Apache-2.0 | E4：`~/.pub-cache/hosted/pub.dev/sherpa_onnx_linux-1.13.8/LICENSE` 首行实测为 `Apache License Version 2.0` | 宽松许可证，保留 LICENSE/NOTICE |
| libsndfile | LGPL-2.1+（另有 gsm 等子组件） | E4：`/usr/share/doc/libsndfile1/copyright` | 本项目不静态链接 |
| libopus | BSD-3-Clause | E4：`/usr/share/doc/libopus0/copyright` | 宽松许可证 |

## 语音引擎与 Chotu 代码许可证


### LtVox 上游引擎源码（可合法用于自有编译）


- `ltvox-esp32c3` 根目录含完整 **Apache License 2.0** 文本（[raw/ltvox-license-content.txt](raw/ltvox-license-content.txt)），同目录另有 `NOTICE`。证据：E4。
- 随附第三方词典/拼音工具许可（`source/ltvox-esp32c3/licenses/`）：
  - `CMUdict.txt`：卡内基梅隆大学 BSD 风格许可证（允许源码与二进制再分发，须保留版权声明与免责条款，E4，[raw/ltvox-license-content.txt](raw/ltvox-license-content.txt)）。
  - `PYPINYIN.txt`：MIT License（Copyright (c) 2016 mozillazg 等，E4，同上）。

- 结论：DIIS 以只读方式引用 LtVox 上游 `main/engine/` 源文件、在 DIIS 自己的构建目录编译出独立 `tts-worker` 二进制，许可证路径**清晰合规**（保留 Apache-2.0 版权头、NOTICE 与词典许可声明即可；仅内部非商业研究使用更无分发障碍）。

### Chotu kit 仓库（缺 LICENSE，不能整仓复制源码）


- 实测 kit 根目录**没有 `LICENSE` 文件**，全仓仅有 `kit-license-grep.txt` 中提到的引用性说明，未见授权条款文件（E4：[raw/kit-root-ls.txt](raw/kit-root-ls.txt)、[raw/kit-license-grep.txt](raw/kit-license-grep.txt)）。`kit/AGENTS.md` 与文档治理说明属于仓库协作约定，**不等同于开源许可证授予**。
- 法律含义：未附加许可证的源代码默认受版权法全面保护（All rights reserved）。虽然本机仓库与 DIIS 远端 GitHub 属同一账号 `Oshibuki`（kit 远端为 `Oshibuki/chotu-tts-audio-agent`），仍遵循最小风险原则：**DIIS 仓库不复制、不内嵌 kit 的 `.cpp/.hpp` 源文件**；仅参考其接口契约，TTS 直接使用有 Apache-2.0 授权的 LtVox 上游源码，音频 PipeWire/ALSA 后端使用公开系统 API 自行实现。若未来确需复用 kit 中某个通用工具函数源码，须先由仓库所有者在 kit 补充明确 LICENSE 或在 DIIS 记书面授权偏差。

## 模型权重、训练语料与测试语料许可证风险


| 资产 | 许可证 / 训练语料风险 | 证据与等级 | 项目边界处理 |
|---|---|---|---|
| LtVox TTS 权重（`acoustic.shared`、`vocoder16.bin`、`speech16.lex`） | 代码仓库 Apache-2.0 **不等于**权重训练语料授权；其训练语料链含 **AISHELL-3（CC BY-NC-ND 4.0）** 的非商业/禁演绎约束 | E1（数据集官方条款）+ 既有审计记录（ADR-010、RK-04、[raw/kit-license-grep.txt](raw/kit-license-grep.txt)） | 严格限定**非商业个人研究**；不将 LtVox 合成声音用于商业售卖、商业客服或闭源商业产品；对外演示/发布须标明非商业与音色来源限制。ND 条款对模型权重衍生定性存在解释空间，保守做法是不再分发微调权重、不做商业部署 |
| sherpa-onnx 流式 Zipformer 模型（14M 或 `bilingual-zh-en-int8`） | sherpa-onnx 代码为 Apache-2.0；但主流中文 Zipformer 模型训练语料同样涉及 AISHELL-3 等含 NC 条款数据集（ADR-010 已记录） | E1 + ADR-010 / RK-04 | 同上，统一按非商业研究定位（docs/16 P13 Known Issues 已列明必须披露） |
| 本机其他现成 ASR 权重（SenseVoice、Paraformer、Parakeet） | 各模型卡许可不同（如 FunASR/SenseVoice 模型卡自有条款），P0 未逐个联网核对模型卡原文 | E0（待核验） | P4 若将 SenseVoice/Paraformer 选入正式验收候选而非仅本地对比参考，须先在 P4 读其本地/官方模型卡许可证并记入该阶段偏差或决策记录 |
| Common Voice `zh-CN`（`~/chotu_eval` 来源） | Mozilla Common Voice 数据集官方条款为 **CC0 1.0**（公有领域贡献） | E1（官方数据集条款）；E4 实测本地 `~/chotu_eval/cache` 与 `clean/`、`challenge/` 未附带 LICENSE 文件（本地清单 [raw/cv-corpus-inventory.txt](raw/cv-corpus-inventory.txt)） | CC0 允许自由使用；但 `challenge` 集中 **70/100 条是本地 TTS 合成音频**（详见下节），并非全部 CC0 人声，测试报告须如实区分来源 |
| 本机 TTS 合成的 challenge 子集 | 由本机引擎生成的派生音频，用于内部测试；若引擎音色/权重受 AISHELL-3 NC 约束，生成音频亦不应作商业语料再分发 | E2/E4（由 [raw/corpus-stats.json](raw/corpus-stats.json) 来源统计推断） | 只作本机 CER/鲁棒性测试，不入 git、不上传公共数据集、不作商业用途（与 Q13「录音/测试资产不入 git」一致） |
| Gemini Live API（P9） | 受 Google API 服务条款、配额与地区可用性约束 | E1 | P9 无 Key 或地区/条款不符时如实 `BLOCKED`，绝不绕过条款 |
| Magpie 云端上游（P8/P11） | 本机网关只是代理，上游模型为云端服务（`location: "cloud"`），转录文本会发往上游供应商，受上游服务条款约束 | E4（网关当前未运行）+ 用户 Q15 决策（ADR-014） | 文档与 UI 必须如实标注「文本经云端处理」，不得声称全链路本地离线；`TEST-SEC-002` 按 ADR-015 双 Profile 验收 |

## 用户授权补充语料：Genshin 中文语音数据集（训练用途）


用户在 P0 执行期间（2026-12-25）明确授权：「`/home/chjlxxc/Music/Genshin7.0_CN/中文 - Chinese` 可使用该数据集中的文件做训练」。P0 对该目录做了**严格只读**盘点（未修改、未播放、未拷贝、未训练），结果如下（E4，[raw/genshin-corpus-inventory.json](raw/genshin-corpus-inventory.json)、[raw/genshin-corpus-sample-checks.json](raw/genshin-corpus-sample-checks.json)）：

| 盘点项 | 实测值 |
|---|---|
| 规模 | **193,353 个 `.wav` 与 193,353 个同名 `.lab` 一一配对**（共 386,706 个文件，总计 97,702,898,150 字节 ≈ **91.0 GiB**） |
| 组织结构 | 3,764 个角色名顶层目录（如 `派蒙`、`荧`、`空`、`七七`、`万叶`、`胡桃` 等均在，另含大量 NPC 目录与 `#Unknown`），4,854 个子目录，常见二级分类为「战斗语音 - Battle」「多人对话 - Conversation」「带变量语音 - Placeholder」「怪物语音 - Monster」「其它语音 - Others」 |
| 音频格式（随机 300 个 wav 抽样读头） | 297/300（99%）为 **48 kHz 单声道 16-bit PCM**，3/300（1%）为 **48 kHz 立体声 16-bit PCM**。用于模型训练或评测前必须按目标模型重采样到 16 kHz（ASR/LtVox）或目标 TTS 采样率，并对立体声先下混单声道，不能假定全部单声道 16k |
| 文本标注质量（随机 1,082 个 `.lab` 抽样） | 空文本 0 条；**94/1,082（约 8.7%）含 `{...}` 游戏脚本变量**（如 `{NICKNAME}`、`{M#他}{F#她}`），且不少文本以 `#` 开头；目录名带「带变量语音 - Placeholder」的样本同样含变量替换语义。这类录音实际读出的称呼与 `.lab` 中变量字面文本**不一致**，若直接当训练真值会注入幻觉标签 |
| 存储位置与空间 | 位于 `/home` 挂载点（`/dev/nvme0n1p5`，825 GB 总容量、**258 GB 可用**，与大容量持久分区同盘，不在仅 80 GB 可用的根分区 `/` 上，也不是 `/tmp`）。预处理和特征缓存若落盘须放在 `/home` 或配置的 `${DIIS_ROOT}` 持久目录下并监控磁盘配额，禁止放 `/tmp`（仅 3 GB tmpfs） |

### 版权、人格权与使用边界（与 ADR-010 非商业研究范围绑定）


1. **版权归属于商业游戏厂商**：该数据集为商业游戏中文配音资产（© 其原权利方），**不是** CC0 或开源许可数据集。用户的本次授权是「本机本地非商业训练/研究使用许可」，**不能改变上游版权属性**。
2. **仅限本地训练与本地研究评测**：
   - 严禁把原始 `.wav`、切片、特征缓存或清单音频写入 git（`.gitignore` 已忽略 `*.wav`，后续数据集索引若含绝对路径也应放本机未跟踪目录）。
   - 严禁把该数据集的音频或转写文本作为上下文上传给 Gemini Live 或云端 Magpie（遵守 ADR-014/015 的 `allow_cloud_audio: false` 与最小外发原则）；训练/微调必须在本机本地完成。
   - 严禁公开发布、分享或商用基于该数据集训练/微调得到的**模型权重、LoRA、说话人嵌入或合成声音样本**；也不得用于冒充配音演员本人或制作误导性深度伪造内容（配音演员声音人格权约束）。
   - 项目文档与 P13 Known Issues 须如实标注「含第三方商业游戏语音衍生物，仅限本机非商业研究，不可分发与商用」。
3. **在 DIIS 路线中的可用位置（按用户授权方向落位，P0 不执行训练）**：
   - **P4 ASR**：① 本地 ASR 领域适配/微调（如 Zipformer/Paraformer 轻量化适配或词表/热词增强）的合规授权语料来源；② 从 `.lab` 与角色目录中筛选干净专有名词句子，作为 `zh-proper`（专有名词）测试的**真人发音补充源**（非合成、带精确角色名/幻想词汇，本地非商业评测，音频不入库），缓解 RK-11。
   - **P5 TTS 与训练型第二候选**：LtVox 本机权重为固定的小参数嵌入式引擎（`acoustic.shared` 仅约 868 KB），本机没有其原始训练流水线，**默认假定 LtVox 权重不可在本机重训**（仍可用于词典/文本归一化校准与固定音色评测）。该数据集的主要训练价值在于**可微调的神经 TTS 第二候选**（如小型可训练 TTS 的说话人/领域微调）或 P5 之后的专项训练阶段。注意本机 GPU 预分配显存仅约 3 GiB（且与系统共享内存），大型 TTS 全参数训练不可行；若开展训练，优先选小模型或参数高效微调（LoRA/adapter），并在训练入口单独制定时长、显存/内存与检查点落盘计划。
   - **数据清洗硬性规则**：训练/评测子集构建时必须默认剔除含 `{`、`}`、`#` 前缀或来自 `带变量语音 - Placeholder` / `#Unknown` 目录的样本，剔除过短非语音语气片段，校验 `.wav` 与 `.lab` 时长匹配（可用本地 VAD 做时长粗筛，避免逐条盲信文件头）。

## 非商业研究范围声明核验结论


1. ADR-010 与 RK-04 记录的许可证风险**全部属实且已用本机文件证据复核**：AISHELL-3（CC BY-NC-ND 4.0）训练语料约束与 kit 缺 `LICENSE` 文件均成立。
2. 在「非商业个人研究、不复制 kit 源码进 DIIS、TTS 只链接 Apache-2.0 LtVox 上游源码、模型与测试录音均不入 git 公开分发」四条纪律下，**P1–P12 的非商业研究与本地验收不存在阻断性法律障碍**。
3. 若用户日后改变定位（例如商业交付、对外发布带模型的安装包、或把 kit 代码 vendor 进 DIIS），必须**先暂停并补齐商业授权/开源许可审查**，重新裁决 RK-04 后方可继续。

## 需后续阶段申请批准的依赖动作汇总


- **P4 入口**：报批获取与所选 sherpa-onnx 库版本匹配的**官方 C/C++ 头文件**（下载源码归档仅取头文件或本地源码构建）；如需复现 14M Zipformer 基线，另报批下载该模型权重到持久目录（非 `/tmp`）。
- **P6 入口**：若首选进程内 WebRTC APM 方案，报批安装 `libwebrtc-audio-processing` 开发包（sudo）或下载源码本地构建；未获批则先用已装的 PipeWire `echo-cancel` 模块做对照 POC（Q12）。
- **P11 入口**：若需实测 Claude Code 后端，报批安装 `@agentclientprotocol/claude-agent-acp`（当前缺 `claude-agent-acp` 可执行文件，E4：[raw/agent-execs-check.txt](raw/agent-execs-check.txt)）；安装时用固定版本并离线缓存或经用户确认的包源，禁止运行时 `npx` 在线拉包（ADR-016）。
