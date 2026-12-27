# AEC 与 Protected Barge-in 设计

> 文档版本 0.1.1 ｜ 状态：Draft ｜ 更新：2026-12-27 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [AECProvider 双路线适配](#aecprovider-双路线适配) · [参考信号链路](#参考信号链路) · [门控与状态机](#门控与状态机) · [Sink 快速排空截流模式](#sink-快速排空截流模式) · [最小 StopReceipt 与 Web 控制台](#最小-stopreceipt-与-web-控制台) · [采集侧与 AecObservation 生产](#采集侧与-aecobservation-生产) · [资源、构建与配置](#资源构建与配置) · [与后续阶段的衔接](#与后续阶段的衔接)


## 范围


本文定义 P6 的 AEC 引擎双路线适配、播放参考信号链路、Protected Barge-in 门控、sink 快速排空截流模式、最小 `StopReceipt` 回执与 Web 控制台范围，是 P6 实现与验收的设计依据。引擎路线裁决见 [ADR-021](../adr/ADR-021-AEC-ENGINE-ROUTE.md)（Accepted 2026-12-26，DEC-P6-003；路线 B 保留 POC-only）；保护规则见 [ADR-004](../adr/ADR-004-AEC-PROTECTED-BARGE-IN.md)（规则 Accepted）；测试口径见 [docs/23](23-BARGE-IN-TEST-SPECIFICATION.md)。对外类型契约仍以 [diis-v0.3.schema.ts](../schemas/diis-v0.3.schema.ts) 为唯一权威——`AecHealth`（:57）、`NearEnd`（:58）、`AecObservation`（:59-66）、`AECProvider`（:67-72）、`BargeInReason`（:181-183）、`TurnDecisionProvider`（:184-187）、`StopReceipt`（:195-200）全部冻结，本文不新增或修改任何公开类型与冻结 Schema。

P6 范围按 [ADR-009](../adr/ADR-009-ROADMAP-GAPS.md) 最小口径（决策原文：「P6 实现最小 stop/前沿回执，P7 扩展为完整事务与账本」）与入口裁决 Q6：**单源（TTS）播放 + 门控状态机 + `StopReceipt` 最小回执 + Web 控制台（ADR-013）**。单源假设：P6 播放源唯一为 TTS（单一播放会话、单一 `playback_generation` 事实源），不存在并发多源竞争参考链路。

**非目标**（P6 明确不做，Out of Scope）：

- `DeliveryLedger` 与 `HEARD/UNCERTAIN/UNHEARD` 结算（`TEST-DLV-001..006` 归 P7；[ADR-005](../adr/ADR-005-PLAYBACK-DELIVERY-LEDGER.md) 语义 P6 不实现，`settled()` 不做）。
- Playback Lease 多源仲裁（[ADR-020](../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md) 决策 5 已列为 P5 非目标、归 P6/P7；P6 依 Q6 只做单源，仲裁留 P7）。
- 编排层会话管理、新 Turn 开始与旧播放独立结算的消费逻辑（P8；P6 只发事件不做会话决策）。
- OQ-08 耳机低回声路径：**NOT COVERED**（RK-18 无硬件载体，登记见 [docs/23](23-BARGE-IN-TEST-SPECIFICATION.md)「NOT COVERED 登记」；不做虚拟节点替代，E3 不冒充 E4）。
- P7 及以后的一切（完整播放事务、多源 Lease、交付报告）。

## AECProvider 双路线适配


冻结接口（schema:67-72）：`AECProvider { id; pushReference(frame); process(capture) → { cleaned, observation }; reset(reason) }`。两条候选路线各自实现同一 native 引擎适配层，经统一的观测组装产出 `AecObservation`；门控（`TurnDecisionProvider`）引擎无关，路线差异被完全封装在适配层内。

**路线 A：进程内 WebRTC APM 适配器**（建议 TU `native/audio-worker/core/aec_engine_apm.*`）

- 依赖 `libwebrtc-audio-processing-1`（pkg-config 名 `libwebrtc-audio-processing-1`）。目标机现状（2026-12-26 只读探测）：仅运行库 `libwebrtc-audio-processing-1.so.3`（包 `libwebrtc-audio-processing-1-3` 1.3-3，PulseAudio 的依赖）；`-dev` 包未装、`/usr/include/webrtc*` 不存在、无 `.pc` 文件，编译条件当前不满足。
- 授权（入口裁决 Q1 **预批**）：**源码构建**上游 `libwebrtc-audio-processing`，免 sudo、pin 上游版本、产物放持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/deps/webrtc-audio-processing/`（禁 `/tmp`）、不安装进系统目录、不污染目标机；许可证（BSD-3-Clause）先登记再动代码（P5/06 提示 7 纪律）。`sudo apt install libwebrtc-audio-processing-dev` 仅作源码构建失败的后备，**届时单独再批**（当前未批）。
- 构建开关：`DIIS_BUILD_AEC` 默认 **OFF** + `pkg_check_modules(libwebrtc-audio-processing-1 ...)`（可经 CMake 变量指向持久盘 prefix），同构 P5 `DIIS_BUILD_LTVOX_TTS` 先例（`native/CMakeLists.txt:29-35` 命名与默认值模式、`native/audio-worker/CMakeLists.txt:55-57` pkg-config IMPORTED_TARGET 模式）。CI 在 OFF 下构建并测试引擎无关层，零 WebRTC 依赖。
- 引擎口径：APM 配 AEC3 回声消除与内建 VAD；帧几何对齐 `native/audio-worker/core/constants.h:12-17`（48 kHz / 2 ch / 480 样本 / 1920 B 每 10 ms 帧）。`health` 映射：APM 创建/初始化失败 → `UNAVAILABLE`；建流或 `reset` 后首帧起 → `ADAPTING`；达收敛判据 → `CONVERGED`；内建状态退化 → `DEGRADED`。`near_end` 取 APM VAD（与能量检测双源融合，见「采集侧」节）。

**路线 B：PipeWire `module-echo-cancel` 对照 POC 适配器**（建议 TU `native/audio-worker/core/aec_engine_pw_probe.*`）

- **零新依赖**：模块二进制已在目标机 `/usr/lib/x86_64-linux-gnu/pipewire-0.3/libpipewire-module-echo-cancel.so`（探测存在；`/etc/pulse/*.pa` 与 `/usr/share/pipewire/` 均未配置随启动加载）。
- POC 纪律：不做任何持久系统配置改动；加载仅在 POC 时间窗内运行期执行（`pw-cli load-module`），用完即卸载，前后快照核对默认 Sink/Source 还原、零残留模块与节点（沿 [ADR-017](../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) Profile V 边界与 `scripts/acceptance/tts-playback-selftest.sh` 手法）。**系统配置改动需批准**（P6 阶段风险列「回声残留；系统配置改动需批准」，`scripts/_data.py:11`；「加载 echo-cancel 模块或改系统音频配置须先获批准」，`scripts/bootstrap/generate.py:62`）——运行期加载/卸载属 POC 时间窗操作，任何写入配置文件的持久改动必须先获负责人书面批准。
- 结构性限制：echo-cancel 在 PipeWire 图内完成消回声，DIIS 只见 cleaned 流，**收敛状态难以观测**（OQ-07 原文括注，docs/13:78）。`health` 只能保守估计：模块不存在/加载失败 → `UNAVAILABLE`；加载后收敛窗内 → `ADAPTING`；窗满且回声残留能量判据满足 → `CONVERGED (estimated)`；残留超标 → `DEGRADED`。估计口径必须在 POC 报告如实标注，不得冒充引擎内部状态。
- `near_end`：模块无对外 VAD，路线 B 由能量检测单源判定（见「采集侧」节）。

**POC 判据表**（OQ-07 终裁数据要求；测量方法冻结于 docs/23「POC 对照测试」）：

| 维度 | 指标 | 数据要求 |
|---|---|---|
| 回声消除效果 | ERLE（远端单讲段，dB）+ 纯回声轮误触发次数 | 双路线同素材、同外放音量档、同测量点；ERLE 时序曲线 + 中位数与 p10 |
| 收敛 | `reference_attached` → `CONVERGED`（或估计收敛）耗时 | 对照 docs/05 AEC 机「收敛 10 s 否则 DEGRADED」线 |
| 资源 | audio-worker 全链路进程 CPU% 与 RSS/PSS 增量 | RK-12；对照 docs/09:16「AEC Wrapper / DSP 70 MB」预算 |
| 可观测性 | health/near_end 可否取自引擎内部状态 | 定性 + 字段级清单；OQ-07 核心问题 |
| 集成成本 | 新依赖面、批准面、对冻结件侵入度 | 定性；两路线均须声明 P3/P5 冻结件零改动 |

**终裁流程**：POC 数据齐 → `lifecycle/P6/04` 登记 `DEC-P6-00x` → [ADR-021](../adr/ADR-021-AEC-ENGINE-ROUTE.md) 由 Proposed 更新为 Accepted（单选一条引擎路线）→ OQ-07 关闭（docs/13 OQ 表与进展行同步属实施期动作，本规格基线不改 docs/13）。

## 参考信号链路


**`pushReference` 取样点**：唯一取样点为**设备写出瞬间**——`PlaybackSinkCore::mark_written(frame, written_ns)`（`native/audio-worker/core/playback_driver.h:154`；由 `native/audio-worker/core/pipewire_playback_sink.cpp:149` 在帧的最后一字节进入设备缓冲时调用，`written_ns` 取 steady clock）。实现方式：组合层新增独立参考 tee 件（建议 TU `native/audio-worker/core/aec_reference_tap.*`），在 sink 组合点挂接可选写出回调复制 PCM 并携带账本行元数据（`PlaybackLedgerEntry` 含 `generation/start_sample/end_sample/written_ns`，playback_driver.h:107-115；harness 导出字段 `wts_ns` 即 `written_ns`，`native/audio-worker/cli/tts_playback_harness.cpp:404`）。PCM 复制口为**新增组合件**，`PlaybackController`/`FrameRing`/`BackpressureSubmitter`/`PlaybackSinkCore` 公开面零改动。

- 对照备选（仅 POC 交叉验证，不作 `pushReference` 来源）：图外回采——`PipeWireDeviceBackend` 已支持绑定自建 null-sink 的 `.monitor` 源（`native/audio-worker/core/pipewire_device_backend.cpp:163-169` 基名+".monitor" 匹配）。代价是经图一跳的不可控延迟，参考须与账本样本级对齐，故只用于 ERLE 测量与路线 B 交叉验证。

**`reference_generation` 语义**：复用 P5 generation 机制，不新造代次概念。驱动维护原子 `playback_generation`（`tts_playback_harness.cpp:224` 同型），`BackpressureSubmitter` 在提交瞬间打帧头（`native/audio-worker/core/playback_driver.cpp:65`），`PlaybackSinkCore::next_output_frame` pop 时过滤旧代帧（陈旧帧计 `discarded_stale_frames`、不产生账本行）。参考帧的代次 = `mark_written` 时刻的 generation；AEC 每条证据输出 `AecObservation.reverse_generation` = 该证据所依据的播放参考代次（schema:59-66 注释原文）。门控已冻结：`src/core/barge-in.ts:11` 要求 `reverse_generation === reference_generation`，否则 `REVERSE_GENERATION_MISMATCH` fail-closed——段切换（generation+1）后旧段回声证据自动过期，满足 docs/05 强制规则 5 与 `TEST-BRG-006`。

**Reference Gap 检测与 `reference_gap` 填充规则**（任一命中即该帧证据 `reference_gap=true`）：

1. 参考断流：采集侧持续产帧而参考 tee 连续 >20 帧（200 ms）无写出行，且不在 EOS/启动零填充窗口（`set_end_of_stream`/`record_startup_zero` 分类，playback_driver.h:166-172）；
2. 采集侧不连续：帧头 `discontinuity=true`（`CapturePipeline` 在 generation 变化/sequence 不连续/ring drop 时打标，`native/audio-worker/core/capture_pipeline.cpp:17-36`）或采集 generation 递增（`AudioSource` 重开）；
3. 时钟漂移：参考 `written_ns` 与采集 `monotonic_timestamp_ns` 的对齐窗漂移 >100 ms；
4. AEC `reset` 后首个参考帧到达前。

状态机映射（2026-12-27 修订，DEC-P6-015，实现口径）：gap **只由 `observation.reference_gap` 表达**；gap 期间 provider 实报的 `observation.health` **不强制改变**（provider 仍为 `CONVERGED` 时保持 `CONVERGED`，不因 gap 改写为 `DEGRADED`），barge-in 状态机保持 `ARMED`，**不调用 `provider.reset()`**；门控由 fail-closed 判决表第 4 行 `observation.reference_gap=true` 命中 `REFERENCE_GAP`（第 3 行 `AEC_NOT_CONVERGED` 先于第 4 行，若把 health 置 `DEGRADED` 会使 `TEST-BRG-004` 期望的 `REFERENCE_GAP` 变成 `AEC_NOT_CONVERGED`）。`BargeInEngine` 在 gap 消除（true→false）时执行恢复路径 `resetAec("reference_gap_recovery")`（`provider.reset()` + `reference_generation+1`，reset ≤3 次/分钟），需新参考帧建立就绪；超速（第 4 次/分钟）不重置 provider/代次，并以 `reference_gap=true` 保持门控抑制，待窗口允许后再补 reset。恢复 reset 后规则 4 使 `reference_gap=true` 直至新代参考帧到达，证据须待 provider 重新收敛且代次与 `ctx.reference_generation` 匹配才可再武装/自动打断。保守口径：gap 窗内 `near_end` 仍如实报 `ECHO_ONLY`/`SILENCE`/`NEAR_END`，但门控在 `REFERENCE_GAP` 一律拒绝（fail-closed 顺序先于 near_end 判定）。与 docs/05 两机联动的差异按实现调整：不单独构造/推进「AEC 机 gap 期间 DEGRADED」状态；gap 仅由 `observation.reference_gap` 表达（DEC-P6-015）。

## 门控与状态机


状态机以 [docs/05](05-STATE-MACHINES.md) 为唯一权威，本文不增删改任何迁移边；P6 实现载体：native audio-worker 生产观测并执行 stop，TS 侧 `protectedBargeIn`（`src/core/barge-in.ts`，P2 冻结的 `TurnDecisionProvider` 实现）执行判决，控制面只上报 `AecObservation` JSON 元数据（PCM 永不进 JSON）。

```mermaid
stateDiagram-v2
  DISARMED --> ARMED: playback_started&aec_converged
  ARMED --> CANDIDATE: near_end
  CANDIDATE --> ARMED: evidence_lost
  CANDIDATE --> STOPPING: gate_ok
  STOPPING --> SILENT: physical_silence
  ARMED --> DISARMED: aec_not_converged
  SILENT --> DISARMED: playback_started
```

Barge-in 机规则（docs/05:93-115 原文口径）：非法转换「DISARMED→STOPPING（自动）；stop accepted 直接视为 SILENT」；Timeout「CANDIDATE 1 s；STOPPING 2 s 告警」；Retry「stop 可重发（幂等）」；Cancel「证据丢失即回 ARMED」；Failure Recovery「静音无法确认则标 estimated，内容记 UNCERTAIN」（UNCERTAIN 内容结算归 P7，P6 只在事件/回执记 confidence 口径）。

```mermaid
stateDiagram-v2
  UNAVAILABLE --> ADAPTING: reference_attached
  ADAPTING --> CONVERGED: converged
  CONVERGED --> DEGRADED: reference_gap|drift
  DEGRADED --> ADAPTING: reset(reverse_generation+1)
  CONVERGED --> ADAPTING: device_change
  ADAPTING --> UNAVAILABLE: failure
  DEGRADED --> UNAVAILABLE: failure
```

AEC 机规则（docs/05:69-91 原文口径）：非法转换「UNAVAILABLE→CONVERGED（跳过自适应）」；Timeout「收敛 10 s 否则 DEGRADED」；Retry「reset 最多 3 次/分钟」；Cancel「reset 可随时」；Failure Recovery「不可用时启用保护策略」（即 `when_aec_unavailable: explicit_stop_only`，docs/04:132）。两机联动（2026-12-27 DEC-P6-015 按实现口径修订）：`ARMED` 的进入/保持以 `aec_converged`（`observation.health == CONVERGED`）为前提，`aec_not_converged` 即回 `DISARMED`（自动打断禁用、显式停止始终有效）；**参考缺口不改变 `observation.health`、不使 barge-in 状态机离开 `ARMED`、不调用 `provider.reset()`**——gap 只由 `observation.reference_gap` 表达，门控在判决层以 `REFERENCE_GAP` 拒绝自动打断（docs/05 的 gap→AEC 机 `DEGRADED` 联动在 P6 实现中不单独建模）。

**`BargeInReason` 9 枚举全判决表**（判决顺序 = `src/core/barge-in.ts` fail-closed 顺序，逐条列出触发条件与测量点）：

| 序 | reason | 触发条件 | 测量/观测点 | 对应测试 |
|---|---|---|---|---|
| 1 | `NOT_PLAYING` | `ctx.playing=false`（无活跃播放会话） | 播放会话状态（`can_submit`/`stop_state`） | 001 对照 |
| 2 | `AEC_UNAVAILABLE` | `obs.health="UNAVAILABLE"` | 引擎 init 失败（A）/模块缺失或加载失败（B） | 003 |
| 3 | `AEC_NOT_CONVERGED` | `health∈{ADAPTING, DEGRADED}` | AEC 状态机 + 10 s 收敛超时 | 001/003 |
| 4 | `REFERENCE_GAP` | `obs.reference_gap=true` | 参考 tee 断流/不连续/漂移（上节规则 1–4） | 004 |
| 5 | `REVERSE_GENERATION_MISMATCH` | `reverse_generation ≠ ctx.reference_generation` | 账本行 generation vs 当前 `playback_generation` | 006 |
| 6 | `NEAR_END_UNKNOWN` | `near_end="UNKNOWN"` | VAD 与能量双源不一致（A）/判据窗不足（B） | 005 |
| 7 | `NO_NEAR_END` | `near_end∈{ECHO_ONLY, SILENCE}` | 双源检测一致判无近端语音 | 001 |
| 8 | `TOO_SHORT` | `near_end_duration_ms < ctx.min_duration_ms` | 近端持续计时（连续 NEAR_END 帧数 × 10 ms） | 001/009 |
| 9 | `OK` | 以上全过且 `near_end="NEAR_END"` 达最短时长 | `interrupt=true` → CANDIDATE → STOPPING | 002/010 |

**`min_duration_ms` 最短插话时长**：默认取 docs/04 冻结配置 `bargein: { min_near_end_ms: 150, when_aec_unavailable: explicit_stop_only }`（`docs/04-SYSTEM-ARCHITECTURE.md:132`）。`src/config/profile.ts` 现无 bargein 字段，P6 扩内部配置层透传（不改 P2 冻结公开类型）。docs/05 强制规则 1–9 与五项测量（Detection / Stop Accepted / Physical Silence Latency、False / Missed Interruption Rate，docs/05:294-306）逐条有效，测量映射见 docs/23。

## Sink 快速排空截流模式


问题：P5 真机实测 explicit stop 后仍有 193/194 帧继续播出、`physical_silence_claimed` 恒 `false`（`tts_playback_harness.cpp:523`；P5/06 提示 2「P6 的 AEC/插话若需『立即静音』语义，须新设计，不要复用 stop」）。`TEST-BRG-008` 的 p95≤250 ms 线要求新的 **sink fast-drain** 能力（入口裁决 Q5a）。

设计（截流模式）：

1. **触发**：`PlaybackController::explicit_stop()` 被接受（`Running→StopAccepted` 唯一一次转移）后，组合层同步置截流标志（原子），sink 进入 fast-drain 模式；
2. **停止取帧**：不再从 staging ring pop 帧——未写出的驻留帧逐帧弃置，**不产生账本行**（账本行只在设备写出瞬间记账，playback_driver.h:141 语义不变）；
3. **零填充至排空**：`on_stream_process` 改为供零直至设备缓冲排空，复用既有零填充三分类口新增独立分类计数 `drain_zero_frames`（与 `startup_zero`/`tail_zero`/`underrun` 不混计），排空完成（quantum 对齐）后调 `sink.stop()` 并记 `drain_complete_ns`；
4. **账本新列 `discarded_unwritten`**：stop 时刻 staging 中未写出即被弃置的帧数，如实计数。恒等式扩展为 `submitted = ledger_rows + discarded_stale_frames + discarded_unwritten`（沿 P5 `submitted=账本+discarded` 核对手法）；与 generation 过滤不混：旧代 pop 丢弃仍计 `discarded_stale_frames`。

**P3 冻结件零改动声明**：`PlaybackController` 的 `explicit_stop` 幂等语义、`StopAccepted` 不可逆、`submit` 门控（`native/audio-worker/core/playback_controller.h:11-27`）全部不动；fast-drain 为组合层新 TU/新模式（建议 `native/audio-worker/core/playback_drain_gate.*`），沿 P5「新 TU 不改冻结件」先例（ADR-020 决策 7）。截流只作用于会话级终止（`explicit_stop`）；段间/引擎间切换仍只走 generation，绝不复用 stop（P5/06 提示 2）。

**TEST-BRG-008 测量口径（Q5 冻结）**：截流启用后，`stop accepted`（`StopReceipt.accepted_ns`）→ **外部回采静音点**（回采通道 RMS 低于冻结阈值且持续 ≥50 ms）；两时刻分别记录（docs/05 规则 6「stop accepted 不等于物理静音」），判据 250 ms 线不动。

## 最小 StopReceipt 与 Web 控制台


**StopReceipt 最小实现**（schema:195-200 冻结签名）：

- `playback_tx_id`：P6 单源播放会话 id（组合层生成并登记证据，格式实施期冻结）；
- `accepted_ns`：`explicit_stop` 状态转移瞬间的 monotonic ns（同 harness `stop_accepted_ns` 口径，`tts_playback_harness.cpp:518-519`）；幂等重发返回首次 `accepted_ns`（docs/05「stop 可重发（幂等）」）；
- `submitted_frontier`：stop 接受时账本最后一行的 `end_sample`（设备写游标，`SampleIndex`）；其后数据从未提交（`discarded_unwritten` 如实记账），符合 schema 注释「stop 接受时已提交设备的前沿；其后数据从未提交」。
- **不做**：`settled()` 与 `DeliveryLedger` 结算（P7）；P6 的物理静音证据仅来自外部回采（008 口径），不产生 HEARD/UNCERTAIN 结论。
- 事件：`playback.stop_accepted`（`schemas/conversation-events.schema.json:110-135`）照冻结 schema 发出；`playback.physical_silence`（:136-150）在外部回采确认后发出，method 按 P6 口径取外部回采（字段值域以 schema 为准，实施期登记）。

**Web 控制台**（ADR-013 迁移策略原文：「P2/P3 先实现控制命令内核与 CLI，Web 控制台在 P6（`explicit_stop_only` 实测）前补齐，P11 扩展审批按钮与列表视图」）：

- P6 范围：极简本地 Web 控制台——HTTP **仅绑定 127.0.0.1**、0600 权限文件随机 token、禁止监听公网或非回环地址（ADR-013 决策 2）；提供显式停止按钮（调 `playback.explicit_stop`，与既有 CLI 等价入口）与只读状态视图（AEC health、barge-in 状态机状态、近期 `BargeInReason` 计数）。
- 控制命令走独立高优先级控制通道（ADR-013 决策 3）；stop 触发来源记录 `non_voice_confirmation`（ADR-013 接口影响）。
- 不做：审批按钮与列表视图（P11）。`TEST-BRG-003` 的「显式停止有效」以 Web 控制台与 CLI 双入口各验证一次。

## 采集侧与 AecObservation 生产


- **near-end 检测双源**：① APM 内建 VAD（仅路线 A）；② 能量检测（两路线共用）——cleaned 流 10 ms 帧 RMS 双阈值带滞回（进/出阈值数值由 POC 标定，DEC-P6 冻结，不拍脑袋）。融合规则：路线 A = VAD 与能量一致才报 `NEAR_END`，不一致报 `UNKNOWN`（保守）；路线 B = 能量单源 + 收敛估计窗，窗内如实报 `UNKNOWN`。融合属引擎适配层内部策略，不改 `AecObservation` 签名。
- **生产者归属**：`AecObservation` 由 audio-worker 进程内新 TU 生产——建议 `native/audio-worker/core/aec_pipeline.*`（引擎无关组装层：持有 `AECProvider` 实现、参考 tee 对齐、双源融合、观测上报）。引擎无关层保持 PipeWire/WebRTC-free 可测（同 `diis_audio_core` 分层，`native/audio-worker/CMakeLists.txt:1-12`），CI 用 fake 采集后端（`IDeviceBackend` 注入缝，`native/audio-worker/core/device_backend.h:12-24`）跑 004/005/006。
- **缺一个采集组合件**：P4 ASR harness 的采集入口是 WAV 文件而非活设备（`native/services/asr/cli/asr_harness.cpp:142`）；P6 需新增组合 harness（建议 `native/audio-worker/cli/aec_bargein_harness.*`）把 `PipeWireDeviceBackend`/`CapturePipeline` 的活采集接入 `AECProvider.process`，并可选转发 cleaned 流到 SharedRing 生产者（为 P8「真采集+AEC+ASR」串联预留，P6 验收不依赖 ASR 链路）。
- **时钟口径**：采集帧 `monotonic_timestamp_ns`、账本 `written_ns`、观测上报与 stop 回执全部用同一 steady/monotonic 时钟（docs/09:57-59「用同一单调时钟打点：用户起声（夹具标注）、检测、stop accepted、物理静音（外部回采通道录音）」）。

**P6 新增件清单**（全部为组合层新 TU/新件，P3/P5 冻结件零改动）：

| 新增件 | 落点（建议） | 职责 | 构建门 |
|---|---|---|---|
| `aec_reference_tap` | `native/audio-worker/core/` | 写出点 tee：复制 PCM + 账本行元数据（generation/写游标/`written_ns`）供 `pushReference` | `diis_audio_core`（可测层） |
| `aec_pipeline` | `native/audio-worker/core/` | 引擎无关组装：持有 `AECProvider`、参考对齐、双源融合、`AecObservation` 生产与上报 | `diis_audio_core`（可测层） |
| `aec_engine_apm` | `native/audio-worker/core/` | 路线 A：进程内 WebRTC APM 适配 | `DIIS_BUILD_AEC`（默认 OFF） |
| `aec_engine_pw_probe` | `native/audio-worker/core/` | 路线 B：PipeWire echo-cancel 对照 POC 适配（运行期加载/卸载 + health 估计） | 既有 PipeWire 门（`DIIS_BUILD_PIPEWIRE_BACKEND`） |
| `playback_drain_gate` | `native/audio-worker/core/` | sink fast-drain 截流模式：停止取帧、零填充排空、`discarded_unwritten`/`drain_zero_frames` 计数 | `diis_audio_core`（可测层） |
| `aec_bargein_harness` | `native/audio-worker/cli/` | 活采集 + AEC + 观测/回执 E4 组合 harness（含外部回采通道） | `DIIS_BUILD_PIPEWIRE_BACKEND` |
| Web 控制台 | `src/playback/`（现为空预留落点）+ 本地静态页 | 显式停止按钮 + 只读状态视图（ADR-013 P6 补齐项） | TS 侧无构建门 |
| profile bargein 节 | `src/config/profile.ts` | `min_near_end_ms`/`when_aec_unavailable` 配置透传 | TS 侧 |

## 资源、构建与配置


- RAM/CPU 预算：docs/09:16「AEC Wrapper / DSP 70 MB」；E4 实测记录 audio-worker RSS/PSS 峰值与 Swap（RK-12），AEC 引擎、POC 与评估进程一律串行（P5/06 提示 6）。
- 构建开关：`DIIS_BUILD_AEC` 默认 OFF（同构 `native/CMakeLists.txt:29-35` 的 `DIIS_BUILD_<FEATURE>` 命名、目标机专属件默认 OFF 模式）；ON 时要求 pkg-config `libwebrtc-audio-processing-1` 可用（源码构建产物经 CMake 变量指向持久盘 prefix）。路线 B 无新构建开关（仅依赖既有 `libpipewire-0.3` 与运行期模块加载）。
- 配置扩展：`src/config/profile.ts` 增 bargein 节（`min_near_end_ms` 默认 150、`when_aec_unavailable` 默认 `explicit_stop_only`，对齐 docs/04:132）；native 侧标定参数（能量双阈值、gap 窗口帧数、drain 分类）以 harness CLI flag 暴露并随证据冻结登记。
- 授权边界汇总：源码构建 = Q1 预批（免 sudo、持久盘、不污染目标机）；`sudo apt` dev 包 = 未批后备、届时单独再批；`module-echo-cancel` 运行期加载 = POC 时间窗 + 快照还原，持久系统配置改动须先批准（`generate.py:62`）。

## 与后续阶段的衔接


- **P7（Playback 与 Delivery）**：Playback Lease 多源仲裁、`DeliveryLedger`/HEARD 结算（TEST-DLV-001..006）、完整 `settled()` 语义归 P7；P6 的 `discarded_unwritten` 账本列与 `stop_accepted`/`physical_silence` 事件为 P7 结算提供前沿事实。
- **P8（Conversation Orchestrator）**：编排层消费 barge-in 结果（`RESPONDING --> CANCELLING: bargein`，docs/05:198），新 Turn 可开始、旧播放独立结算（强制规则 8）。
- **OQ-11**：docs/23 已冻结 Proposed 阈值与报告格式，五项指标实测值产出后按实施期流程关闭 OQ-11（P6 出口判据「五项指标有实测值」，`scripts/_data.py:11`）。
