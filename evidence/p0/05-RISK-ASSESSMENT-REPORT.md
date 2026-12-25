# P0 风险分析报告

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[P0 原有风险复核](#p0-原有风险复核) · [P0 新识别风险（已写入风险登记表）](#p0-新识别风险已写入风险登记表) · [风险登记表维护规则确认](#风险登记表维护规则确认)


本报告是对 `lifecycle/P0/RISK-REGISTER.md`（P0 交付物「风险登记表」的权威载体）的分析说明。所有新增与修订风险均已同步写入 [P0 风险登记表](../../lifecycle/P0/RISK-REGISTER.md)，此处解释证据来源、触发条件、阶段影响与应对预案。状态均为 `Open`（除已由门禁机制控制、持续监控外，P0 不关闭任何技术风险）。

## P0 原有风险复核


| 风险 ID | P0 复核结论 | 证据 / 变化 |
|---|---|---|
| RK-01 目标设备 AEC 效果不足，插话不可用 | 维持 Open，可能性与影响不变（中/高） | 本机物理 SN6140 Source/Sink 就绪、PipeWire 自带 `echo-cancel` 模块与 `libpipewire` dev 齐全，但 P0 禁录音未做声学测试；且桌面存在 RNNoise 虚拟源，误接会干扰 AEC（[raw/audio-nodes-summary.json](raw/audio-nodes-summary.json)） |
| RK-02 Gemini 模型/接口变更 | 维持 Open（高/中） | 与模型供应商接口演进相关，不受本机硬件影响；P9 隔离 Adapter |
| RK-03 350 MB 超预算（Node 基线加 AEC） | 维持 Open（中/中），需结合多进程总预算区分口径 | 若仅算 Node 运行时 + C++ audio-worker 不含独立 ASR 模型进程，350 MB 较有把握；若把流式 ASR 模型进程算进同一预算则极紧（Zipformer int8 推理 PSS 通常 300 MB 量级）。P1 冻结接口时明确预算口径是「音频+编排核心」还是「含模型进程」 |
| RK-04 模型或 Chotu 许可证不允许预期用途 | 维持 Open（高/高），已补充实证 | kit 根目录确认无 `LICENSE`（[raw/kit-root-ls.txt](raw/kit-root-ls.txt)）；LtVox 上游代码 Apache-2.0 但其权重语料 AISHELL-3 CC BY-NC-ND 4.0 约束不变。补充纪律：DIIS 不复制 kit 源码，只编译 Apache-2.0 LtVox 上游源码（见 [03-依赖与许可证报告](03-DEPENDENCY-AND-LICENSE-REPORT.md)） |
| RK-05 语音触发危险 Agent 操作 | 维持 Open（中/高） | ADR-013/016 已落实非语音审批（127.0.0.1 Web + 0600 token / CLI）与 ACP 权限只回 `allow_once`/`reject_once` |
| RK-06 音频意外上传 | 维持 Open（低/高） | `allow_cloud_audio: false` 与 `TEST-SEC-002` Profile A 约束；新增 RK-16 指出本机 FlClash TUN 给抓包归因带来的实现复杂度 |
| RK-07 设备播放位置不准致 HEARD 高估 | 维持 Open（中/中） | 源码审计确认 kit `AudioOut::write` 只返回成败、无播放位置回报（`ports.hpp`），DIIS 必须用 PipeWire 时钟自测播放位置并留不确定裕量 |
| RK-08 云端地区、费用或条款限制 | 维持 Open（中/中） | 本机环境变量未见 Gemini Key（[raw/env-key-names-only.txt](raw/env-key-names-only.txt)），P9 真实 API 大概率 BLOCKED，已有 Mock 过 P10 的预案 |
| RK-09 Magpie 上游为云端模型 | 维持 Open 并上调紧迫性说明（中/高） | P0 实测 Magpie 本地网关（127.0.0.1:3425）**未运行**（连接拒绝、无进程、端口未监听，[raw/magpie-models.txt](raw/magpie-models.txt)），模型清单未能采集。文本经云端上游处理的隐私属性不变（ADR-014） |
| RK-10 ACP 桥接器跨版本权限/取消语义漂移与路径配置错误 | 维持 Open（中/高），已补充本机实测版本 | 本机 `codex-acp` 2.16.1、`codex` 0.179.0、`codebuddy` 2.191.9 已装且支持 `--acp`；但 `claude-agent-acp` 缺失未装（[raw/agent-execs-check.txt](raw/agent-execs-check.txt)）。Claude 验收须待 P11 报批安装桥接包后进行 |

## P0 新识别风险（已写入风险登记表）


以下 RK-11 至 RK-18 是本轮只读调查首次查实的新风险：

| ID | 风险摘要 | 可能性 | 影响 | 核心证据与后果 | 缓解措施（权威登记见 RISK-REGISTER） |
|---|---|---|---|---|---|
| RK-11 | 测试集素材构成缺口：`test.tsv` 无阿拉伯数字与拉丁词；已落盘 clips 少；challenge 多为 TTS | 高 | 中 | `test.tsv` 10,626 行（2,804 人）中阿拉伯数字 0 行、拉丁字母词 0 行、汉字数字字符 3,538 行（2,072 人）；`cache/clips` 实际仅 **852 个 `.mp3`**（覆盖 852 行/622 说话人，其余 9,774 行只有元数据未解包，`zh-CN_test_0.tar` 506 MB 在本机未动）。`clean` 400 条 wav 来自 267 人（满足 `zh-base` 200 条 ≥10 人）；`challenge` 100 条中 **70 条为 TTS 合成**、30 条为 CV（digits 10 条 + noise 20 条 5dB SNR）。Q13 设想直接从 CV 抽 `zh-mix`（中英混读）与阿拉伯数字读法源将落空（[raw/cv-test-pool-stats.json](raw/cv-test-pool-stats.json)、[raw/cv-clips-availability.json](raw/cv-clips-availability.json)、[raw/corpus-stats.json](raw/corpus-stats.json)） | P4 入口前裁决测试子集来源：`zh-base` 用 clean 400 条；`zh-num` 区分汉字数字（CV 充足）与阿拉伯数字文本规范化后读法（需 TTS 或真人补录）；`zh-mix`/`zh-proper` 若 CV 无源，用经授权的自录真人子集或显式标注合成来源比例，绝不把 TTS 测得的 CER 冒充真人录音 CER；如需从 tar 解包更多 CV wav 到持久盘（非系统目录外乱写），在 P4 入口一并报批 |
| RK-12 | 内存余量偏紧与 Swap 抖动引发音频实时性下降 | 中 | 高 | `MemAvailable` 约 5.63 GiB、Swap 已用 2.1 GiB（[raw/meminfo-head.txt](raw/meminfo-head.txt)、[raw/swapon.txt](raw/swapon.txt)）；桌面常驻 Electron/浏览器类进程多。P4/P5 模型加载叠加 P11 Agent 进程后可能触发换页，造成 PipeWire 采集丢帧或 AEC 参考错位 | P4 起每个阶段记录进程 RSS/PSS/VmHWM 与 `/proc/meminfo` Swap 使用；模型进程独立且限制 ORT intra-op 线程（1–2 线程）；音频线程内存预分配+mlock（仅对自有音频缓冲，失败降级不致命）；P11 默认单活跃 Agent 会话 |
| RK-13 | LtVox 全局指针/arena 非重入与 `request_id` 忽略导致串音或错误取消 | 高（若同进程多实例）/ 低（独立进程后） | 高 | `ltvox_tts.cpp` `(void)request_id;` 且覆盖 `extern "C"` 全局 `acoustic`/`vocoder`；`g6_bridge.cpp` `g6_work_arena()` 返回全局单块 `ch8_voc_buf` 数组，无锁（E2，见 [02-源码调查报告](02-SOURCE-AUDIT-REPORT.md)）。同进程跑双实例会覆盖权重基址与共享 scratch，出现错声/爆音 | 强制一个 LtVox 实例一个 OS 进程（`TEST-TTS-007` 双实例=两个独立进程）；DIIS 写自有桥接 TU 支持显式 `.spk` 路径与单实例绑定；`Sink` 回调内核对活跃 `request_id` 与取消标志，非零返回触发引擎 `-15` 中止，适配层做超时兜底 |
| RK-14 | ASR/sherpa 构建链资产断档：14M 权重与 `/tmp/g2` 已清空、sherpa 无头文件、ORT 多版本并存 | 高 | 中 | `/tmp/g2` 与 `/tmp/g6` 不存在（tmpfs 重启清空）；kit `build_*.sh` 硬编码 `/tmp/g2` 路径无法直接执行；系统与 pub-cache 均无 sherpa 头文件；机器上并存 ORT 1.21、1.32.0 与 sherpa 自带版（E4，[raw/kit-build-and-model-details.txt](raw/kit-build-and-model-details.txt)、[raw/headers-check.txt](raw/headers-check.txt)） | DIIS 不依赖 kit 的 `/tmp` 构建产物；模型与依赖一律放持久盘（如配置指定的 `${DIIS_ROOT}/models` 或用户批准路径，绝不放 `/tmp`）；P4 入口报批补齐同版本 sherpa 头文件（优先只取官方头文件源码包）并固定单一自洽 sherpa+ORT 组合（独立进程 RPATH 隔离）；本地已有完整 `bilingual-zh-en-int8` 流式 Zipformer 可免下载立即开测，14M 基线复现可选报批 |
| RK-15 | Magpie 本地网关未启动或上游不可用导致 LLM 阶段测试阻塞 | 中 | 高 | P0 两次连接 `127.0.0.1:3425` 均 Connection refused、无 magpie 进程（E4，[raw/magpie-models.txt](raw/magpie-models.txt)）；即便启动后，其 `location: "cloud"` 上游仍依赖网络与配额 | DIIS 连接本地 Magpie 失败时快速失败并给出可操作错误提示（不静默回退到未知模型）；`model` 无默认缺失拒启（Q17）；P8/P11 实测入口条件增加「确认 Magpie 已启动且 `/v1/models` 可达、用户已显式指定模型名」检查项 |
| RK-16 | FlClash TUN 与本地代理端口干扰 `TEST-SEC-002` 网络外发审计归因 | 中 | 高 | `FlClash` TUN（28.0.0.0/30）UP 且默认有本地代理监听 7897（E4，[raw/ip-link.txt](raw/ip-link.txt)、[raw/ss-ltnp.txt](raw/ss-ltnp.txt)）。只看物理网卡可能漏掉经 TUN 转发的公网流量；只看目的 IP 白名单又可能把指向本地代理端口后的上游连接误判 | P11 执行 `TEST-SEC-002` 时在计划中写明抓包接口集合（`any` 或同时含 `wlp1s0` + `FlClash`，排除纯 `lo` 但单独审计回环上的音频数据块）并做进程级 socket 归因；Profile B（`offline_local_only`）优先采用物理断网/禁用非回环路由的硬隔离方式验证公网出站=0（届时现场报批执行） |
| RK-17 | Chotu 预存未提交改动被误改或基线漂移 | 中 | 高 | P0 开始前 kit 就有 5 个已修改文件与未跟踪 `tools/soak/`（[raw/chotu-git-porcelain-before.txt](raw/chotu-git-porcelain-before.txt)），分支为 `feature/g7-g8-g9`。若其他自动化任务在 P0–P13 期间修改 kit，仅用 `git status` 对比行文本可能掩盖文件内容二次变化 | DIIS 所有脚本与 Agent 指令明确禁止对 kit 目录写操作（包括禁止在其目录内跑构建输出到默认路径）；以「HEAD commit + `git diff` 内容哈希快照 + porcelain 对比」作基线（本次 HEAD 与 porcelain 前后一致已验证）；DIIS 编译所需 LtVox 源码只读引用自独立上游目录 `ltvox-esp32c3`（`811d669`） |
| RK-18 | 用户确认无 USB 声卡硬件，`TEST-AUD-004` 物理 USB（Profile U）无载体；低回声耳机增量用例亦受限 | 高（物理覆盖缺口确定存在） | 中 | `lsusb` 与 `wpctl status` 仅有内置 HDA SN6140，无 USB Audio Class 设备（E4，[raw/lsusb.txt](raw/lsusb.txt)）。原 `TEST-AUD-004` 前置为 USB 声卡，未插则原口径 BLOCKED；用户于 2026-12-25 明确确认无硬件并选择修订口径 | 已立项 [ADR-017](../../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md)：P3 采用 Profile V 专用 PipeWire 虚拟节点断连/重建替代判据（10/10 ≤5s，不碰系统默认节点，判据随 P1 签字生效），结果须标 `PASS (Profile V per ADR-017)` 与 `Profile U NOT COVERED`；RK-18 保持 Open 追踪物理 USB 覆盖缺口并在 P13 Known Issues 披露，绝不伪造 PASS；P6 耳机低回声增量另行确认 |

## 风险登记表维护规则确认


1. `lifecycle/P0/RISK-REGISTER.md` 为风险登记表唯一权威表；本文件负责解释证据和上下文，后续阶段新增/降级/关闭风险直接在登记表中更新并链接对应阶段证据。
2. 高优先级且影响近期入口的风险排序：**RK-04（许可证边界，贯穿始终）→ RK-14（P4 头文件与权重来源）→ RK-15（P8/P11 Magpie 启动）→ RK-12（内存余量）→ RK-11（P4 测试集构成）→ RK-16（P11 网络隐私审计）**。
3. P0 报告未执行任何验收测试（P0 属文档审查阶段，无独立 Test ID），以上所有风险均不得因「P0 门禁材料完成」而自动标记缓解或关闭。

### 用户 P0 中途补充授权对应的新增风险 RK-19（已同步登记表）


| ID | 风险摘要 | 可能性 | 影响 | 证据与应对 |
|---|---|---|---|---|
| RK-19 | Genshin 中文配音集（193,353 对 wav+lab，约 91.0 GiB）的商业版权/配音人格权约束，及脚本变量占位符文本与录音不一致 | 中 | 高 | 用户 2026-12-25 授权可用于训练。仅限**本机本地非商业训练与研究评测**：严禁上传云端（Magpie/Gemini）、严禁入 git、严禁公开分发或商用微调权重/LoRA；抽样 1,082 条 `.lab` 有 94 条（约 8.7%）含 `{NICKNAME}`/`{M#...}{F#...}` 变量或 `#` 前缀，必须默认剔除；音频以 48 kHz 单声道为主、约 1% 为立体声，须下混并按目标采样率重采样。清洗与训练细则见 [03-依赖与许可证报告](03-DEPENDENCY-AND-LICENSE-REPORT.md)。同时 `zh-proper` 专有名词真人评测可从该集清洗筛选（本地使用，来源单独标注，部分缓解 RK-11） |
