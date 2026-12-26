# ADR-021 AEC 引擎路线：进程内 WebRTC APM 与 PipeWire module-echo-cancel

> 文档版本 0.2.0 ｜ 状态：Accepted ｜ 更新：2026-12-26 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)


## 状态


Accepted（2026-12-26 POC 数据完成后终裁，登记 `DEC-P6-003`；选中**候选 A 进程内 WebRTC APM** 为验收链路引擎路线，**候选 B PipeWire `module-echo-cancel` 保留为 POC-only 对照适配器**、不进验收链路。数据见 [EV-BRG-POC-001](../evidence/p6/EV-BRG-POC-001.md)（非 TEST ID，E4 目标机受控 null-sink 回环测量 + E3 单测）；参数标定见 `DEC-P6-002`。OQ-07 从本 ADR 视角已有裁决结论，docs/13 的 OQ 表保持 **Open** 至 P6 独立门禁人工签字后由 #80 关闭）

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


Accepted（数据先说，时间戳先于结论；数据 [EV-BRG-POC-001](../evidence/p6/EV-BRG-POC-001.md)，`DEC-P6-003`）：

1. **选中候选 A：进程内 WebRTC APM 为验收链路 AEC 引擎路线**（`native/audio-worker/core/aec_engine_apm.*`，`DIIS_BUILD_AEC` 默认 OFF + pinned source-built `libwebrtc-audio-processing` v1.3 prefix）。理由（POC 实测，按 OQ-07 核心问题排序）：
   - **可观测性（决定因素）**：候选 A 的 `health` 直接读 APM 内部状态（`echo_return_loss_enhancement`、`divergent_filter_fraction`、`residual_echo_likelihood_recent_max`），`near_end` 为 APM 内建 VAD 与能量双源融合；候选 B 的模块不暴露收敛/残差/VAD 状态，`health` 只能由 cleaned 残差能量估计并强制标注 `(estimated)`，`near_end` 仅为能量单源（与 OQ-07 原文「前者难以观测收敛状态」一致）。POC 中候选 B 的估计收敛（约 5.0 s 窗口）与外部 ERLE 稳定收敛（约 5.55 s）存在估计口径差，且无法从引擎侧交叉验证。
   - **保护链路确定性**：候选 A 进程内闭环、参考 tee 样本级对齐、可做 10 ms 帧级 `reverse_generation`/reset 作废与 CI 确定性测试（`diis_aec_apm_tests` 及后续 E3 用例）；候选 B 依赖 PipeWire 图内运行期模块、WirePlumber 会重路由自建流（需 `pw-link` 重连）、DSP 位于 pipewire-pulse 进程外部，且系统配置边界需要额外审批/快照纪律。
   - **资源与集成**：两路线 PSS/RSS 均在 docs/09 70 MB 预算内；候选 B 在受控 null-sink 回环下外部 ERLE 更高（中位约 80 dB vs 候选 A 约 36 dB），但该优势不抵消可观测性与保护确定性差距，且候选 A 已满足 ERLE 判据方向与 10 s 收敛线（外部 ERLE 达中位−3 dB 并持续 1 s 约 1.25 s，APM 内部健康判据约 2.3 s）。
2. **落选路线地位：候选 B 保留为 POC-only 对照适配器**（`native/audio-worker/core/aec_engine_pw_probe.*` + `diis_aec_pw_probe_tests` + `scripts/acceptance/aec-poc-pw.sh` 及 POC 测量脚本）。它不进验收链路、不作为默认生产 AEC 引擎；其 `health` 估计口径（`health_is_estimated()`/`health_label()` 带 `(estimated)`、`health_basis()`）与 `near_end` 能量单源限制永久如实披露。保留用于：后续 OQ-07 复核、对照基准与 `AECProvider` 可替换性证明。
3. **冻结面零改动承诺不变**：`AECProvider`/`AecObservation`/`TurnDecisionProvider`/`StopReceipt` 签名不改；P3/P5 冻结件零改动；两路线适配器都只经冻结 `AECProvider` 接缝接入，门控保持引擎无关。
4. **测量口径与限制**：本次 POC 为**非 TEST ID** 评估证据（`evidence/p6/EV-BRG-POC-001.md`）。双路线使用同一确定性合成远端素材、同一 transient null-sink 回环采集链路与同一外部 ERLE 计算脚本；物理外放→麦克风声学路径、zh-barge 实录真插话子集（待 Q2 时间窗）、60 s 连续三轮 smoke 与 10 min 采集尝试（后者受共享桌面采集断点影响不采用）均为 smoke/受控口径，不计入 `TEST-BRG-001..010` 判定，仅作 OQ-07 路线裁决数据。

## 替代方案


- **不做 POC 直接选进程内 APM**：违背 ADR-004 延期裁决与 OQ-07 验证方法（「P6 双方案 POC」），且 dev 依赖条件当前不满足，否决。
- **不做 POC 直接选 PipeWire 模块**：收敛状态不可观测是 OQ-07 原文点名的缺陷，`health` 只能估计，001/003 判据风险未经量化，否决。
- **首选 `sudo apt install libwebrtc-audio-processing-dev`**：未经批准的提权安装违反 P6 约束（ADR-004「禁止擅自 sudo 安装」）；仅作源码构建失败的后备且届时单独再批（Q1），否决为首选。
- **引入第三方引擎（如 speexdsp echo-cancel）**：超出 ADR-004 双方案范围、新增依赖与许可证面，P6 不考虑。
- **选择候选 B 作为验收路线**（POC 后评估）：候选 B 零新依赖且在受控 null-sink 回环下外部 ERLE 更高，但 `health` 只能估计、收敛状态与外部 ERLE 稳定点存在约 0.5 s 估计差、无 VAD（near_end 单源）、DSP 在 pipewire-pulse 进程且依赖图路由/审批边界，无法满足 OQ-07 对可观测收敛状态的核心要求，否决为验收路线；保留为 POC-only 对照。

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
- **候选 B 系统配置边界**：`module-echo-cancel` 仅 POC 时间窗内运行期加载，用完即卸载；前后快照核对默认 Sink/Source 还原、残留模块/节点/配置零写入；任何持久系统配置改动须先获负责人书面批准（P6 风险列「系统配置改动需批准」；`generate.py:62`）。POC 实施偏差：运行期加载使用 `pactl load-module module-echo-cancel`（映射到同一个 PipeWire `libpipewire-module-echo-cancel.so`，可返回模块 id 供可靠卸载）；一次性 `pw-cli load-module` 的模块属于客户端本地上下文、进程退出即销毁，故不用于时间窗持久模块。
- **终裁落地**：本 ADR 已由 Proposed 更新为 Accepted（2026-12-26）；候选 A 进入验收链路；候选 B 适配器保留为 POC-only 参照（适配器与单测在 `diis_audio_core` 内可编译，但不进验收运行链路/不被验收 harness 选用）；docs/13 OQ-07 表保持 Open、进展行记录本裁决，等待 P6 独立门禁签字后由 #80 关闭（`DEC-P6-003`；加载实现与测量口径偏差见 `DEC-P6-004`）。

## 验收要求


- `TEST-BRG-001..010` 按 [docs/23](../docs/23-BARGE-IN-TEST-SPECIFICATION.md) 冻结口径执行（判据原文以 docs/11 为准，阈值冻结表见 docs/23）；
- POC 报告含 docs/22「POC 判据表」六维数据（双路线实测与外部回采，标注非 TEST ID 评估证据，存 `evidence/p6/`）：[EV-BRG-POC-001](../evidence/p6/EV-BRG-POC-001.md)；
- 五项指标（Detection / Stop Accepted / Physical Silence Latency、False / Missed Interruption Rate）有实测值（OQ-11；P6 出口判据 `scripts/_data.py:11`）；
- OQ-08 耳机路径维持 **NOT COVERED (no hardware)**（RK-18，登记见 docs/23），不做虚拟节点替代。
