# P0 初始风险登记

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[风险](#风险)

## 风险

| ID | 风险 | 可能性 | 影响 | 缓解 | 状态 |
|---|---|---|---|---|---|
| RK-01 | 目标设备 AEC 效果不足，插话不可用 | 中 | 高 | 早期 POC；explicit_stop_only | Open |
| RK-02 | Gemini 模型/接口变更 | 高 | 中 | Adapter 隔离；P9 复查 | Open |
| RK-03 | 350 MB 超预算（Node 基线加 AEC） | 中 | 中 | 早测 PSS | Open |
| RK-04 | 模型或 Chotu 许可证不允许预期用途（LtVox/Zipformer 训练语料含 AISHELL-3 CC BY-NC-ND 4.0；kit 仓库缺 LICENSE 文件） | 高 | 高 | 限定非商业研究范围（ADR-010）；P0 许可证报告逐项核验并写明不可商用交付 | Open |
| RK-05 | 语音触发危险 Agent 操作 | 中 | 高 | 默认拒绝；非语音审批 | Open |
| RK-06 | 音频意外上传 | 低 | 高 | 默认关闭；TEST-SEC-002 | Open |
| RK-07 | 设备播放位置不准致 HEARD 高估 | 中 | 中 | 不确定裕量与回采校验 | Open |
| RK-08 | 云端地区、费用或条款限制 | 中 | 中 | 本地链路兜底 | Open |
| RK-09 | Magpie 上游为云端模型：文本转录出域与断网/上游故障导致 LLM 不可用；模型误配或误报 local 标签 | 中 | 高 | location 如实标 cloud、音频不外发（ADR-014）、`model` 手动指定缺失拒启、TEST-SEC-002 双 profile（ADR-015） | Open |
| RK-10 | ACP 桥接器跨版本权限/取消语义漂移；跨用户路径配置错误导致启动失败或越权 | 中 | 高 | 预置 Profile 实测验收（本机已有 codex-acp 2.16.1 与 codebuddy --acp，claude-agent-acp 未装待 P11 报批）；权限只回 once 且 DIIS 裁决（ADR-016）；可移植路径解析单测与 `realpath` 校验 | Open |
| RK-11 | 测试集素材构成缺口：Common Voice `test.tsv` 无阿拉伯数字与拉丁词；`cache/clips` 仅 852 个 mp3 落盘；challenge 100 条中 70 条为 TTS 合成 | 高 | 中 | `zh-base` 用 clean 400 条（267 人）；`zh-num` 汉字数字用 CV 筛选，阿拉伯数字/中英混读 `zh-mix` 在 P4 入口裁决真人补录或显式标注合成来源；`zh-proper` 真人专有名词可优先从用户已授权的 Genshin 中文语料清洗筛选（本地评测不入 git，须与开源测试集分开标注来源）；合成 CER 与真人 CER 分开报告（[证据](../../evidence/p0/05-RISK-ASSESSMENT-REPORT.md)） | Open |
| RK-12 | 内存可用余量偏紧（采集时 MemAvailable 约 5.63 GiB）且 Swap 已用 2.1 GiB，多模型与 Agent 进程并发引发换页与音频实时抖动 | 中 | 高 | 模型进程独立并限制 ORT 线程；音频缓冲预分配；P4 起逐阶段记录 RSS/PSS 与 Swap；P11 默认单活跃 Agent 会话；继续弃用常驻 Lemonade（[证据](../../evidence/p0/05-RISK-ASSESSMENT-REPORT.md)） | Open |
| RK-13 | LtVox 封装层忽略 `request_id` 且覆盖全局 `acoustic`/`vocoder` 指针、共享全局 arena，同进程多实例或并发合成会串音/串状态 | 高 | 高 | 每个 LtVox 实例独立 OS 进程（`TEST-TTS-007` 用两个独立进程或实例+Mock）；DIIS 自有桥接 TU 不写死用户路径；Sink 回调核对活跃 `request_id` 与取消标志并以非零返回触发引擎 `-15`（[证据](../../evidence/p0/02-SOURCE-AUDIT-REPORT.md)） | Open |
| RK-14 | sherpa 构建与权重断档：`/tmp/g2` 与 14M Zipformer 权重已随 tmpfs 清空；本机 sherpa 预编译库缺 C/C++ 头文件；多套 ORT 版本并存易混链 | 高 | 中 | 模型与依赖只放持久盘（禁 `/tmp`）；P4 入口报批补齐同版本 sherpa 官方头文件（或固定版本源码构建共享 ORT）；每进程固定单一 sherpa+ORT 组合；先用本机已齐的 `bilingual-zh-en-int8` 流式权重开测（[证据](../../evidence/p0/02-SOURCE-AUDIT-REPORT.md)） | Open |
| RK-15 | Magpie 本地网关未运行（P0 时 127.0.0.1:3425 连接拒绝、无进程）或上游故障导致 LLM 调用阻塞 | 中 | 高 | P8/P11 入口检查 Magpie 已启动且 `/v1/models` 可达、用户已显式配置 `model`；连接失败快速失败不静默切换未知模型（ADR-014）（[证据](../../evidence/p0/01-ENVIRONMENT-REPORT.md)） | Open |
| RK-16 | FlClash TUN（28.0.0.0/30）与本地代理监听干扰 `TEST-SEC-002` 流量抓包与进程归因 | 中 | 高 | `TEST-SEC-002` 抓包覆盖 TUN+物理网卡并结合 PID/UID socket 归因，区分回环与本机虚拟网桥；Profile B 采用物理断网/硬隔离验证公网出站=0（届时现场报批）（[证据](../../evidence/p0/04-HARDWARE-CAPABILITY-REPORT.md)） | Open |
| RK-17 | Chotu 仓库预存 5 个修改文件与 `tools/soak/` 未跟踪目录，后续自动化误写或基线内容漂移 | 中 | 高 | 严禁在 kit 目录构建/写入/执行 git 变更命令；同时比对 HEAD、`git status --porcelain` 与 `git diff` 哈希；编译 TTS 只读引用独立 LtVox 上游目录（`811d669`）（[证据](../../evidence/p0/06-PROJECT-BASELINE.md)） | Open |
| RK-18 | 确认无 USB 声卡硬件（用户 2026-12-25 确认）：物理 USB 热插拔（Profile U）无硬件载体；P6 耳机低回声自动插话增量用例亦受硬件限制 | 高 | 中 | **已选定口径修订路线并立项 [ADR-017](../../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md)**：P3 `TEST-AUD-004` 采用 Profile V（自建专用 PipeWire 虚拟节点断连/重建 10 次，10/10 ≤5s，严禁动系统默认节点）验收，结果须标注 `PASS (Profile V per ADR-017)` 与 `Profile U: NOT COVERED`；物理 USB 覆盖缺口保留至 RK-18 与 P13 Known Issues 披露，补得 USB 声卡后补跑 Profile U；P6 耳机增量另行询问（[证据](../../evidence/p0/04-HARDWARE-CAPABILITY-REPORT.md)） | Open |
| RK-19 | Genshin 商业配音语料的版权/配音人格权约束，以及 `{NICKNAME}` 等脚本占位符（抽样约 8.7%）导致的文本-语音标签错配污染训练与评测 | 中 | 高 | 仅限用户已授权的**本机非商业训练与研究评测**（2026-12-25）：音频/切片/特征/微调权重一律不入 git、不上传云端、不公开分发或商用；训练子集强制剔除含 `{}`、`#` 前缀及 `带变量语音 - Placeholder` / `#Unknown` 目录样本；立体声下混、48k 重采样与时长粗筛后落持久盘（禁 `/tmp`）；LtVox 固定权重不假定可重训（[证据](../../evidence/p0/03-DEPENDENCY-AND-LICENSE-REPORT.md)） | Open |
