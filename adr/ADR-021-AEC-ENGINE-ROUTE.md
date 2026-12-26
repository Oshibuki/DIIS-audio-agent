# ADR-021 AEC 引擎路线：进程内 WebRTC APM 与 PipeWire module-echo-cancel

> 文档版本 0.1.0 ｜ 状态：Proposed ｜ 更新：2026-12-26 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)


## 状态


Proposed（2026-12-26 随 P6 规格基线发布；按 [docs/23](../docs/23-BARGE-IN-TEST-SPECIFICATION.md)「POC 对照测试」产出双路线数据并经项目负责人终裁、`DEC-P6-00x` 登记后更新为 Accepted，OQ-07 随之关闭；终裁前 OQ-07 保持 Open）

## 背景


[ADR-004](ADR-004-AEC-PROTECTED-BARGE-IN.md) 状态节原文（:7-9）：「Accepted（插话保护规则 Accepted 且 P1 复核通过）；AEC 具体实现选型 Proposed —— P1 裁决为非本阶段阻塞性延期项，按原计划留 P6 双方案 POC 终裁（WebRTC APM 运行库在但缺 dev 头文件、PipeWire 内置 echo-cancel 模块，禁止擅自 sudo 安装；接口 `AECProvider` 已冻结，选型不影响 P1/P2 契约）（日期 2026-12-25）」；其迁移策略（:41）「PipeWire 模块与进程内 APM 经 POC 选型（OQ-07）」。

- OQ-07 原文（[docs/13](../docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md):78）：「使用 PipeWire echo-cancel 还是进程内 WebRTC APM（前者难以观测收敛状态）｜P6 双方案 POC｜P6」。
- P6 阶段风险列（`scripts/_data.py:11`）：「回声残留；系统配置改动需批准」；bootstrap 约束（`scripts/bootstrap/generate.py:62`）：「加载 echo-cancel 模块或改系统音频配置须先获批准；AEC 选型按 OQ-07 做对比」。
- 目标机事实（2026-12-26 只读探测）：**只有运行库无 dev 头**——`/usr/lib/x86_64-linux-gnu/libwebrtc-audio-processing-1.so.3`（包 1.3-3，PulseAudio 依赖）已装；`libwebrtc-audio-processing-1-dev` 未安装、`/usr/include/webrtc*` 不存在、无 `.pc` 文件（pkg-config 条件不满足）。`/usr/lib/x86_64-linux-gnu/pipewire-0.3/libpipewire-module-echo-cancel.so` 存在但未配置随启动加载。
- RK-18（无 USB 声卡/耳机载体）限制 OQ-08 耳机增量用例；RK-12（内存余量紧）要求 POC 与 E4 串行。
- P5 交接约束（`lifecycle/P5/06-NEXT-PHASE-HANDOFF.md` 提示 2/5）：段切换只走 generation、`explicit_stop` 不可逆、stop accepted ≠ 物理静音；目标机 PipeWire 1.6.4 + WirePlumber 0.5.14 默认策略忽略显式路由机制，定向路由用 `pw-link` 重连自建流端口。

## 问题


P6 采用哪条 AEC 引擎路线，才能在冻结的 `AECProvider`/`AecObservation` 契约（[schema](../schemas/diis-v0.3.schema.ts):57-72）下产出可信观测（`health` 可观测、`near_end` 可信、`reverse_generation` 与账本对齐），支撑 `TEST-BRG-001..010` 达标并收口 OQ-07？

## 决策


Proposed（决策点 = POC 数据，终裁前不预设胜者）：

1. **双候选并行进入 POC 对照**（设计与适配口径见 [docs/22](../docs/22-AEC-PROTECTED-BARGE-IN-DESIGN.md)「AECProvider 双路线适配」）：
   - **候选 A：进程内 WebRTC APM 适配器**——`DIIS_BUILD_AEC` 默认 OFF + pkg-config `libwebrtc-audio-processing-1`；依赖经**源码构建**（入口裁决 Q1 预批：免 sudo、pin 上游版本、产物放持久盘、不污染目标机）；
   - **候选 B：PipeWire `module-echo-cancel` 对照 POC 适配器**——零新依赖，运行期加载、用完即卸、快照还原；不触持久系统配置（改动需批准）。
2. **决策点 = POC 数据**：按 docs/23「POC 对照测试」冻结口径产出五维数据（ERLE/回声残留、收敛时间、CPU、可观测性、集成成本，判据表见 docs/22）；数据齐后由项目负责人单选一条路线、登记 `DEC-P6-00x`，本 ADR 更新为 **Accepted**，OQ-07 关闭。
3. **无论选中哪条**：冻结签名（`AECProvider`/`AecObservation`/`TurnDecisionProvider`/`StopReceipt`）不改；P3/P5 冻结件（`PlaybackController`/`FrameRing`/`BackpressureSubmitter`/`PlaybackSinkCore`/`pipewire_playback_sink` 公开面）零改动；未选中路线的适配器不进验收链路。

## 替代方案


- **不做 POC 直接选进程内 APM**：违背 ADR-004 延期裁决与 OQ-07 验证方法（「P6 双方案 POC」），且 dev 依赖条件当前不满足，否决。
- **不做 POC 直接选 PipeWire 模块**：收敛状态不可观测是 OQ-07 原文点名的缺陷，`health` 只能估计，001/003 判据风险未经量化，否决。
- **首选 `sudo apt install libwebrtc-audio-processing-dev`**：未经批准的提权安装违反 P6 约束（ADR-004「禁止擅自 sudo 安装」）；仅作源码构建失败的后备且届时单独再批（Q1），否决为首选。
- **引入第三方引擎（如 speexdsp echo-cancel）**：超出 ADR-004 双方案范围、新增依赖与许可证面，P6 不考虑。

## 优点


- 数据说话收口 OQ-07，避免纸面选型；两条路线在目标机均有已核实的可行路径（源码构建预批 / 模块二进制已在）。
- POC 与 E4 验收复用同一素材（zh-barge）与同一测量口径（外部回采、账本时钟），边际成本低、数据可直接进 ADR-021 终裁与 OQ-11 观测。
- `DIIS_BUILD_AEC` 默认 OFF 保证 CI 与其他机器零 AEC 依赖构建（同构 `DIIS_BUILD_LTVOX_TTS` 先例）。

## 缺点


- POC 增加一轮串行设备时间（RK-12 设备独占纪律）。
- 候选 B 的 `health` 为估计口径（`CONVERGED (estimated)`），即便选中也须在观测与报告中永久如实披露；「回声残留」风险（P6 风险列）在候选 B 下更难归因。
- 候选 A 引入新第三方源码依赖面：上游版本须 pin、许可证（BSD-3-Clause）须先登记再动代码（P5/06 提示 7）；源码构建失败时后备路径需要另行审批（sudo apt，未批）。

## 接口影响


无。`AecHealth`/`NearEnd`/`AecObservation`/`AECProvider`（schema:57-72）、`BargeInReason`/`TurnDecisionProvider`（:181-187）、`StopReceipt`（:195-200）全部冻结不改；引擎差异封装于 native 适配 TU（`aec_engine_apm.*` / `aec_engine_pw_probe.*`），TS 侧只见统一的 `AecObservation` JSON 元数据与 `protectedBargeIn` 判决（`src/core/barge-in.ts`）。

## 迁移策略


- **候选 A 源码构建授权（Q1 预批）**：免 sudo；上游 checkout/tarball pin 版本并登记 SHA-256 与许可证；产物安装到持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/deps/webrtc-audio-processing/`（禁 `/tmp`、不写系统目录）；CMake 经变量指向该 prefix。构建失败后备 `sudo apt install libwebrtc-audio-processing-dev` **届时单独再批**。
- **候选 B 系统配置边界**：`module-echo-cancel` 仅 POC 时间窗内运行期加载（`pw-cli load-module`），用完即卸载；前后快照核对默认 Sink/Source 还原、残留模块/节点=0；任何持久系统配置改动（随启动加载、写 PipeWire/PulseAudio 配置文件）须先获负责人书面批准（P6 风险列「系统配置改动需批准」；`generate.py:62`）。
- 终裁后：本 ADR 状态改 Accepted 并注明选中路线与 DEC 编号；docs/22 双路线章节保留、标注终裁结果；OQ-07 与 docs/13 进展行同步属实施期动作。

## 验收要求


- `TEST-BRG-001..010` 按 [docs/23](../docs/23-BARGE-IN-TEST-SPECIFICATION.md) 冻结口径执行（判据原文以 docs/11 为准，阈值冻结表见 docs/23）；
- POC 报告含 docs/22「POC 判据表」五维数据（标注非 TEST ID 评估证据，存 `evidence/p6/`）；
- 五项指标（Detection / Stop Accepted / Physical Silence Latency、False / Missed Interruption Rate）有实测值（OQ-11；P6 出口判据 `scripts/_data.py:11`）；
- OQ-08 耳机路径维持 **NOT COVERED (no hardware)**（RK-18，登记见 docs/23），不做虚拟节点替代。
