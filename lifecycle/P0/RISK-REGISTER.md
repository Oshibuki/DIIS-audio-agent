# P0 初始风险登记

> 文档版本 0.4.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[风险](#风险)

## 风险

| ID | 风险 | 可能性 | 影响 | 缓解 | 状态 |
|---|---|---|---|---|---|
| RK-01 | 目标设备 AEC 效果不足，插话不可用 | 中 | 高 | 早期 POC；explicit_stop_only | Open |
| RK-02 | Gemini 模型/接口变更 | 高 | 中 | Adapter 隔离；P9 复查 | Open |
| RK-03 | 350 MB 超预算（Node 基线加 AEC） | 中 | 中 | 早测 PSS | Open |
| RK-04 | 模型或 Chotu 许可证不允许预期用途（LtVox/Zipformer 训练语料含 AISHELL-3 CC BY-NC-ND 4.0；kit 仓库缺 LICENSE 文件） | 高 | 高 | 限定非商业研究范围（ADR-010）；P0 许可证报告逐项核验并写明不可商用交付。**P5 已实施**：LtVox 仅只读引用上游 pin `811d669`（Apache-2.0）源码与固定权重、不复制 kit 无 LICENSE 代码（kit `LICENSE` 缺失单列 RK-17）；全部 TTS 证据与音质报告头部带「仅限本机非商业研究」声明（`EV-TTS-001`/`EV-TTS-008`/`P5-V12-QUALITY-REPORT.md`）；MeloTTS 候选 MIT（DEC-P5-006） | Open（已缓解，残余披露：不可商用交付边界不变，发布阶段 P13 复核） |
| RK-05 | 语音触发危险 Agent 操作 | 中 | 高 | 默认拒绝；非语音审批 | Open |
| RK-06 | 音频意外上传 | 低 | 高 | 默认关闭；TEST-SEC-002 | Open |
| RK-07 | 设备播放位置不准致 HEARD 高估 | 中 | 中 | 不确定裕量与回采校验 | Open |
| RK-08 | 云端地区、费用或条款限制 | 中 | 中 | 本地链路兜底 | Open |
| RK-09 | Magpie 上游为云端模型：文本转录出域与断网/上游故障导致 LLM 不可用；模型误配或误报 local 标签 | 中 | 高 | location 如实标 cloud、音频不外发（ADR-014）、`model` 手动指定缺失拒启、TEST-SEC-002 双 profile（ADR-015） | Open |
| RK-10 | ACP 桥接器跨版本权限/取消语义漂移；跨用户路径配置错误导致启动失败或越权 | 中 | 高 | 预置 Profile 实测验收（本机已有 codex-acp 2.16.1 与 codebuddy --acp，claude-agent-acp 未装待 P11 报批）；权限只回 once 且 DIIS 裁决（ADR-016）；可移植路径解析单测与 `realpath` 校验 | Open |
| RK-11 | 测试集素材构成缺口：Common Voice `test.tsv` 无阿拉伯数字与拉丁词；`cache/clips` 仅 852 个 mp3 落盘；challenge 100 条中 70 条为 TTS 合成 | 高 | 中 | **P4 已按裁决缓解并如实披露**（DEC-P4-003/014，`EV-ASR-011`/`016..019`）：`zh-base` 用 CV clean 200 条（165 说话人）；`zh-num` 50 与 `zh-mix` 50 由 LtVox 上游合成并标注 `synthetic`（无真人来源，绕开 P5）；`zh-proper` 50 条 Genshin 真人专有名词（仅本机非商业评测，不入 git）；四子集清单入库 `evidence/asr/corpus/`（同清单/同参考/同归一化，`zh-num` 用 `digits="hanzi"`）；真人 CER 与合成 CER 分表报告，不合并头条 CER | **Open（已缓解，残余披露）**——`zh-num`/`zh-mix` 仍无真人来源；14M Zipformer 基线权重未下载，未复现 kit ADR-0002 的 13.57%/32.11%（DEC-P4-004）；`digits="hanzi"` 与逐字母英文计分口径交互诊断见 DEC-P4-017 |
| RK-12 | 内存可用余量偏紧（采集时 MemAvailable 约 5.63 GiB）且 Swap 已用 2.1 GiB，多模型与 Agent 进程并发引发换页与音频实时抖动 | 中 | 高 | 模型进程独立并限制 ORT 线程；音频缓冲预分配；P4 起逐阶段记录 RSS/PSS 与 Swap；P11 默认单活跃 Agent 会话；继续弃用常驻 Lemonade（[证据](../../evidence/p0/05-RISK-ASSESSMENT-REPORT.md)） | Open |
| RK-13 | LtVox 封装层忽略 `request_id` 且覆盖全局 `acoustic`/`vocoder` 指针、共享全局 arena，同进程多实例或并发合成会串音/串状态 | 高 | 高 | 每个 LtVox session 独占独立 OS 进程（`open()` 托管 spawn `diis-tts-ltvox-service`；`TEST-TTS-007` 按 P5 决策用两个独立进程实例）；DIIS 自有桥接 TU 不写死用户路径；因上游忽略 `request_id`，桥接层改用内部单调 `attempt_id` + session 原子取消标志核对并以非零返回触发引擎 `-15`，非取消 `-15` 映射 `UNAVAILABLE`（P5 设计见 ADR-020/docs/20）（[证据](../../evidence/p0/02-SOURCE-AUDIT-REPORT.md)）。**P5 已实测验证**：`TEST-TTS-007` E4 PASS——双进程隔离机器核对（切换瞬间双 PID 存活、0700 scratch 目录/ring memfd inode/RSS 全互异）+ 设备写出时刻账本新旧代重叠样本三轮均=0（含 cancel/kill -9 注入，[EV-TTS-007](../../evidence/tts/EV-TTS-007.md)）；`-15` 三态判定 E3 全绿（[EV-TTS-009](../../evidence/tts/EV-TTS-009.md)） | Open（已缓解并经 E4 验证，残余：上游非重入约束永久有效，禁止同进程多实例） |
| RK-14 | sherpa 构建与权重断档：`/tmp/g2` 与 14M Zipformer 权重已随 tmpfs 清空；本机 sherpa 预编译库缺 C/C++ 头文件；多套 ORT 版本并存易混链 | 高 | 中 | **P4 已缓解**（DEC-P4-002/013，`EV-ASR-002`/`EV-ASR-010`）：只补 sherpa-onnx v1.13.8 官方头文件（SHA-256 入档），链接本机 pub-cache 预编译库与随附 ORT 1.28.2；`SherpaOnnxPrebuilt.cmake` 用 `-Wl,--disable-new-dtags` 写 `DT_RPATH` 固定单一 sherpa+ORT 组合，抗 `LD_LIBRARY_PATH` 混链已在目标机 `/proc/<pid>/maps` 验证；模型与依赖只放持久盘（禁 `/tmp`）；14M 基线权重未下载（DEC-P4-004） | **Open（已缓解，残余披露）**——依赖位于本机 `~/.pub-cache` 持久盘路径，换机/换版本须重建并按 `sherpa-service-check.sh` 复核；多套 ORT 仍存在，仅靠 `DT_RPATH` 隔离 |
| RK-15 | Magpie 本地网关未运行（P0 时 127.0.0.1:3425 连接拒绝、无进程）或上游故障导致 LLM 调用阻塞 | 中 | 高 | P8/P11 入口检查 Magpie 已启动且 `/v1/models` 可达、用户已显式配置 `model`；连接失败快速失败不静默切换未知模型（ADR-014）（[证据](../../evidence/p0/01-ENVIRONMENT-REPORT.md)） | Open |
| RK-16 | FlClash TUN（28.0.0.0/30）与本地代理监听干扰 `TEST-SEC-002` 流量抓包与进程归因 | 中 | 高 | `TEST-SEC-002` 抓包覆盖 TUN+物理网卡并结合 PID/UID socket 归因，区分回环与本机虚拟网桥；Profile B 采用物理断网/硬隔离验证公网出站=0（届时现场报批）（[证据](../../evidence/p0/04-HARDWARE-CAPABILITY-REPORT.md)） | Open |
| RK-17 | Chotu 仓库预存 5 个修改文件与 `tools/soak/` 未跟踪目录，后续自动化误写或基线内容漂移 | 中 | 高 | 严禁在 kit 目录构建/写入/执行 git 变更命令；同时比对 HEAD、`git status --porcelain` 与 `git diff` 哈希；编译 TTS 只读引用独立 LtVox 上游目录（`811d669`）（[证据](../../evidence/p0/06-PROJECT-BASELINE.md)） | Open |
| RK-18 | 确认无 USB 声卡硬件（用户 2026-12-25 确认）：物理 USB 热插拔（Profile U）无硬件载体；P6 耳机低回声自动插话增量用例亦受硬件限制 | 高 | 中 | **已选定口径修订路线并立项 [ADR-017](../../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md)**：P3 `TEST-AUD-004` 采用 Profile V（自建专用 PipeWire 虚拟节点断连/重建 10 次，10/10 ≤5s，严禁动系统默认节点）验收，结果须标注 `PASS (Profile V per ADR-017)` 与 `Profile U: NOT COVERED`；物理 USB 覆盖缺口保留至 RK-18 与 P13 Known Issues 披露，补得 USB 声卡后补跑 Profile U；P6 耳机增量另行询问（[证据](../../evidence/p0/04-HARDWARE-CAPABILITY-REPORT.md)） | Open |
| RK-19 | Genshin 商业配音语料的版权/配音人格权约束，以及 `{NICKNAME}` 等脚本占位符（抽样约 8.7%）导致的文本-语音标签错配污染训练与评测 | 中 | 高 | 仅限用户已授权的**本机非商业训练与研究评测**（2026-12-25）：音频/切片/特征/微调权重一律不入 git、不上传云端、不公开分发或商用；训练子集强制剔除含 `{}`、`#` 前缀及 `带变量语音 - Placeholder` / `#Unknown` 目录样本；立体声下混、48k 重采样与时长粗筛后落持久盘（禁 `/tmp`）；LtVox 固定权重不假定可重训，**P5 已明确不使用 Genshin 训练或克隆（列非目标），后续训练另报方案**；**P5 收口事实（#68）**：「不克隆不微调」以能力声明如实落地并经目标机测试断言（`capabilities` 无克隆/微调/语速，`test:ltvox:target` PASS + 契约 `tts-ltvox-service.test.ts`），P5 评测语料为自建冻结 120 条（`corpus_sha256 f490f03b…`，与 Genshin 语料零交叉），全程无微调权重产出（[证据](../../evidence/p0/03-DEPENDENCY-AND-LICENSE-REPORT.md)） | Open |
