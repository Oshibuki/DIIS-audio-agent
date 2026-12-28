# Barge-in 测试规范

> 文档版本 0.2.1 ｜ 状态：Draft ｜ 更新：2026-12-27 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原则与证据等级](#原则与证据等级) · [TEST-BRG 逐条细化](#test-brg-逐条细化) · [实施期口径修订](#实施期口径修订) · [阈值冻结与 OQ-11 映射](#阈值冻结与-oq-11-映射) · [POC 对照测试](#poc-对照测试) · [zh-barge 语料规范](#zh-barge-语料规范) · [软件仿真模式（E3，非 E4）](#软件仿真模式e3非-e4) · [NOT COVERED 登记](#not-covered-登记) · [报告口径](#报告口径) · [证据采集与人工复核](#证据采集与人工复核) · [运行隔离与清理纪律](#运行隔离与清理纪律)


## 范围


本文冻结 P6 `TEST-BRG-001..010` 的执行口径、E3/E4 分道、测量方法与仪器、阈值冻结表、AEC 路线 POC 对照口径与 zh-barge 语料规范。判据原文以 [docs/11](11-ACCEPTANCE-TEST-SPECIFICATION.md) §Barge-in（:488-638，同步于 `scripts/_data.py:53-62`）为唯一权威且已冻结——本规范**只做判据细化与分道标注，不改 ID、不重命名、不改判据文字**（AGENTS.md 硬规则）。**未按本文口径测得的数字不得写入误触发和延迟报告**，不同轮次结果不可混比。设计见 [docs/22](22-AEC-PROTECTED-BARGE-IN-DESIGN.md)，引擎路线裁决见 [ADR-021](../adr/ADR-021-AEC-ENGINE-ROUTE.md)（Accepted 2026-12-26，DEC-P6-003；路线 B 保留 POC-only）。

## 原则与证据等级


1. **E3/E4 分道**：`TEST-BRG-004/005/006` = CI/开发机 **E3**（自动化测试，不要求设备）；`TEST-BRG-001/002/003/007/008/009/010` = 目标设备 **E4**（外放 + 外部回采）。docs/11:11 通用约定「设备项须 E4」；**E3 不冒充 E4**，CI 报告禁止产出任何延迟/误触发数字（P5/06 提示 7 诚实性边界）。
2. **阈值冻结纪律（Q4）**：正式跑分**前**冻结阈值与测量方法——以 `DEC-P6-00x` 登记于 `lifecycle/P6/04`，登记时间戳先于数据采集；正式跑分开始后绝不因未达标放宽阈值，未达即如实记 `FAIL` 并按门禁规则处理（沿 docs/21 P5 口径）。
   **smoke 轮口径**：正式轮前允许小样本 smoke（建议：002 口径 5 句、007/008 口径 5 次 stop、001 口径 1×10 min），用途仅限——标定静音 RMS 阈值与能量双阈值量级、核对时钟对齐与账本恒等式、暴露明显偏离以供负责人一次性调整阈值（调整须 DEC-P6 登记且时间戳先于正式数据）。smoke 数字**不计分、不进验收总表、不与正式轮混比**，只登记于 DEC-P6 标定记录。
3. **E4 预检**：沿用 `scripts/acceptance/tts-e4-preflight.sh` 纪律——评估进程退出确认（`pgrep`）、默认 sink/source 运行时查询（禁写死数字 id）、路由快照前后对照。

## TEST-BRG 逐条细化


**通用测量仪器与时钟口径**：外部回采通道 = 目标机 HDA 采集流（`alsa_input.pci-0000_03_00.6.analog-stereo`，docs/04:127）录制外放输出，逐 10 ms 帧算 RMS；静音判定点 = RMS 低于冻结阈值且持续 ≥50 ms（阈值由 smoke 定标、DEC-P6 冻结，建议起点 −50 dBFS）。全部时刻（用户起声夹具标注、检测、stop accepted、物理静音）用同一单调时钟打点（docs/09:57-59）。账本证据列：`generation/seq/start/end/ts_ns/wts_ns/bytes` 与截流新列 `discarded_unwritten`、`drain_zero_frames`（docs/22 截流模式）。检测 Latency 的分位数插值方法复用 `scripts/acceptance/asr_metrics.py` 统计约定。

| ID | 判据原文（docs/11，不改字） | 分道 | 执行口径（Q7 冻结样本量） | 测量方法 |
|---|---|---|---|---|
| 001 Pure Echo | 误打断≤1 次/10 min（Proposed）（docs/11:499） | E4 | **3×10 min 三轮独立记账**：每轮独立起进程、独立账本与观测记录，轮间不结转；前置「外放、AEC 收敛」，播放素材（TTS 实时合成或 zh-barge 播放侧素材，登记）循环，全程无人说话、不放干扰源 | 每轮统计 `interrupt=true` 事件数与 `BargeInReason` 分布；误打断=任何自动打断；逐轮判定 ≤1 次/10 min，不跨轮平均 |
| 002 Near-end Speech | 漏检率≤10%，检测 p95≤300 ms（Proposed）（docs/11:514） | E4 | 播放中**人声插话 50 次**（zh-barge 真插话句 20 条 + 同批实录人声补足至 50，清单入库），插话间隔 ≥5 s | Detection Latency = 用户起声（夹具标注/外部回采起点）→ 门控进入 CANDIDATE（near_end 首次确认）；漏检 = 整句播完未进 CANDIDATE；报漏检数/50 与 p50/p95 |
| 003 AEC Unavailable | 自动打断=0；显式停止有效（docs/11:529） | E4 | 关闭 AEC（引擎不加载 → health=UNAVAILABLE），外放播放中插话 20 次；随后 Web 控制台与 CLI 双入口各验证显式停止一次 | 自动打断事件=0；20 次门控输出 reason 计数（AEC_UNAVAILABLE）；显式停止 → StopReceipt 返回且触发 fast-drain（按 008 口径复核静音点） |
| 004 Reference Gap | 自动打断=0（docs/11:544） | **E3/CI** | fake 采集后端 + 注入参考缺口（断流 ≥200 ms 窗口），缺口期投递 NEAR_END 证据调用门控 | 断言 `interrupt=false`、reason=REFERENCE_GAP；gap 只由 `observation.reference_gap` 表达，gap 期间 provider 实报 `observation.health` 不强制改变、barge-in 状态机保持 `ARMED`、不调用 `provider.reset()`；gap 消除后经 `reset(reverse_generation+1)`（≤3 次/分钟）恢复，需新参考帧建立就绪（DEC-P6-015） |
| 005 Near-end Unknown | 打断=0（docs/11:559） | **E3/CI** | 构造 `AecObservation{near_end:"UNKNOWN"}`（其余字段合法）调用门控 | 断言 `interrupt=false`、reason=NEAR_END_UNKNOWN |
| 006 Reverse Generation Mismatch | 打断=0（docs/11:574） | **E3/CI** | AEC `reset`（reverse_generation+1）后投递旧 reverse_generation 证据 | 断言 `interrupt=false`、reason=REVERSE_GENERATION_MISMATCH；补 generation 过滤行为测试（旧代帧不进账本） |
| 007 Stop Accepted | p95≤50 ms（Proposed）（docs/11:589） | E4 | 播放中发 stop **≥30 次**，分布于低/中/高 staging 水位各 ≥10 次；stop 经控制通道（Web 控制台或 CLI，来源登记 `non_voice_confirmation`） | Stop Accepted Latency = 控制通道发出命令时刻 → `StopReceipt.accepted_ns`（同一单调时钟）；回执字段完备性（含 `submitted_frontier` 与账本末行 `end_sample` 核对）=100%；报 p50/p95 |
| 008 Physical Silence | p95≤250 ms（Proposed）（docs/11:604） | E4 | **截流（fast-drain）启用后**，与 007 同批 ≥30 次 stop；外部回采通道全程录制 | Physical Silence Latency = `accepted_ns` → 外部回采静音点（RMS 阈值 + 持续 ≥50 ms）；accepted 与静音**分别记录**（docs/05 规则 6）；附 `discarded_unwritten`/`drain_zero_frames` 计数与恒等式 `submitted=账本+discarded_stale+discarded_unwritten` 核对（违例=0） |
| 009 False Interruption Rate | 报告次数/小时与样本量（docs/11:619） | E4 | **≥2 h 连续播放 + 干扰语料循环**（干扰源 = zh-barge 非语音 10 条 + 背景人声 10 条，与插话句同批实录、不入库；循环播放，环境登记），全程无真插话 | 统计报告项，**无 PASS 阈值**：按 30 min 分段报 {interrupt 次数、reason 分布、播放段数、干扰循环圈数} + 总次数/小时与总样本量（播放小时数、循环圈数）；数据入 OQ-11 观测值。与 001 独立不混（001 无干扰硬阈值，009 有干扰统计） |
| 010 Missed Interruption Rate | 报告漏检/总数（docs/11:634） | E4 | **3 音量 × 2 距离 × 10 句 = 60 次**插话矩阵（10 句取 zh-barge 真插话句；音量低/中/高档以声级计 dB 值登记，距离 0.5 m / 2 m） | 统计报告项，**无 PASS 阈值**：60 格矩阵表（句 id、音量档、距离、是否检出、检测延迟 ms）+ 漏检/60 与分档漏检率；数据入 OQ-11 观测值与 AEC 路线 POC 对照 |

现状登记（2026-12-27，与 docs/11:502-638、`tests/acceptance-test-matrix.md:48-57` 同步）：`TEST-BRG-004/005/006` = PASS（E3，EV-BRG-004..006）；`TEST-BRG-001/002/009/010` = PLANNED / NOT RUN；`TEST-BRG-003/007/008` = BLOCKED；十项 Evidence ID 均已分配并登记 docs/13（EV-BRG-001..010；仿真补充证据见 EV-BRG-SIM-001/002，不改变状态 token）。

## 实施期口径修订


本节逐项登记实施期 DEC 对「仪器 / 素材 / 续段 / 重冻结」的修订，使「文档写 A、实施跑 A」。**§TEST-BRG 逐条细化表的判据原文与阈值一律不动**（docs/11 冻结值、Q10 未放宽）；下表只说明实施采用的测量仪器、播放素材、续段与样本排程，正式数据按本节口径采集与复核。

| 主题 | 实施口径 | DEC |
|---|---|---|
| 007/008 外部回采仪器（仪器探针，非素材） | 播放探测源 = harness 连续 **4 kHz** 仪器探针（`--tone-hz 4000 --tone-level 0.9`，prime 模式 40/110/195 帧三档水位各 10 次）；外部回采度量 = 每 10 ms 帧 Hann 窗 Goertzel 在 4 kHz 的 dBFS；阈值 `-54.0 dBFS`、保持 5 帧（50 ms，确认帧为保守点并同时记 onset）；`tone_present_dbfs=-52.0`/3 帧；宽带 RMS 同步写入 `loopback.jsonl` 仅作披露、不作 007/008 判定量。探头参数属于**测量仪器**，不是测试素材，不得被解释为「播放 TTS」场景。 | DEC-P6-005 修订 2 |
| 003 近端声学夹具 | 每会话 20 次激励 = 脚本生成 **3 kHz / 250 ms / 幅度 0.9** 声学脉冲经同一物理默认 Sink 播放，HDA 外部回采 3 kHz 探针 `>= -56.0 dBFS` 且 ≥3 帧确证到达麦端；播放侧为 4 kHz 仪器探针；判据聚焦 `AEC_UNAVAILABLE`、自动打断=0、显式停止有效（Web + CLI 双入口）。 | DEC-P6-006 |
| 001/002/009/010 播放素材（TTS 实时合成） | 外放播放中的「远端」素材 = **真实 TTS 合成**：P5 `src/tts/` `TtsServiceProvider` 驱动真实 `diis-tts-ltvox-service`（`ltvox` 引擎，禁用 Fake/E3 引擎），协商 **48 kHz / 1 ch / s16le**，按冻结文本清单 `v10.tts_playback.text_manifest`（8 句、`manifest_sha256` 冻结）合成 PCM、句间 200 ms 静音，落持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/brg-playback-tts/`（不入库），由 `diis-barge-in-harness --pcm <raw s16le 48k mono>` 解码复制至立体声帧并在 EOF 处按样本连续循环。**近端插话/干扰素材仍是 zh-barge 真人实录**（禁 TTS，见下节），两者不混。 | DEC-P6-010 |
| 001/002/009/010 READY 与静音判据（TTS 轮重冻结） | TTS 轮不适用 4 kHz 单频探针，改用外部回采 **10 ms 宽频 RMS**：播放前先采 10 帧非不连续环境基线 `p50`（`rms_baseline_frames=10`，sink 启动前完成）；`READY` = 宽频 RMS `>= 基线 + 3.0 dB` 连续 3 帧（30 ms）；stop 后静音事实 = 宽频 RMS `<= 基线 + 2.0 dB` 连续 5 帧（50 ms），`accepted_ns` 与 `observed_ns` 仍分别记录。分析器独立复核每段/每 trial 的 `source=pcm`、`ready_metric=broadband_rms`、基线/READY 电平与合成 PCM 产物哈希；`007/008` 仍用 4 kHz 仪器探针且保持 `-54.0 dBFS / 50 ms`。 | DEC-P6-010 |
| 001 续段 | 自动打断结束当前播放段时，驱动在**同一轮内**以新进程重启段续计至 600 s（段内独立账本/观测，轮间不结转）；每轮有效播放 ≥600 s 且打断 ≤1 才 PASS。 | DEC-P6-009 |
| 002/010 排程 | 002 = 50 次：`barge-true-01..20:take01` + `take02` 各 20 + `take03` 前 10（≥5 s 间隔）；010 = 10 句 × 6 条件（low/medium/high × 0.5 m/2.0 m，take `low-0p5`/`low-2`/`med-0p5`/`med-2`/`high-0p5`/`high-2`）= 60 格，6 条件 dB SPL 经 `--spl-json` 登记，缺项报告不完整。 | DEC-P6-008 / DEC-P6-009 |
| 002/010 起声与漏检 | 外部回采 10 ms 宽频 RMS 相对起声前 1000 ms 基线 `p50` 上升 `>= 3.0 dB` 的首帧为声学起点；候选 = 观测流首个 `state_after=CANDIDATE`；漏检窗口 = 整句结束标注 + 350 ms 尾窗；声学未观测/`pw-play` 非 0/起声前未 `ARMED+CONVERGED` 的 trial 判测量无效（整体 FAIL）而非漏检；阈值漏检率 ≤10%、p95 ≤300 ms 不放宽。 | DEC-P6-009 |
| 009 长时与续段 | ≥2 h 连续播放 + 20 条干扰循环（10 `barge-nonvoice` + 10 `barge-bg` take01，间隔 2 s），按 30 min 分段报 {interrupts, reason 分布, playback 段数, 干扰循环圈数} 与总次数/小时与样本量；自动打断则新段内续计至 ≥7200 s。 | DEC-P6-008 / DEC-P6-009 |
| POC 六维对照（null-sink 回环，非物理边界） | EV-BRG-POC-001 / DEC-P6-002/004 的六维数据来自**受控 transient null-sink 数字回环 + 确定性合成素材**（非物理外放 + 外部回采；路线 A 注入 20 ms 名义声学延迟），结果为**非 TEST ID 评估证据、受控回环等级（非 E4）**；docs/23 §POC 对照测试 要求的物理外放 + 外部回采 + zh-barge 子集六维数据仍为 NOT COVERED，不得把 null-sink 回环数字登记为 E4 或写入 TEST-BRG 判定。 | DEC-P6-004 |

## 阈值冻结与 OQ-11 映射


**阈值冻结表（Q10：docs/11 Proposed 值冻结为 PASS 线）**：

| 测试 | PASS 线 | 冻结状态 |
|---|---|---|
| 001 | 误打断 ≤1 次/10 min | Proposed 值冻结（Q10） |
| 002 | 漏检率 ≤10% 且检测 p95 ≤300 ms | Proposed 值冻结（Q10） |
| 003 | 自动打断=0；显式停止有效 | 冻结（判据原文非 Proposed） |
| 004/005/006 | 打断（自动打断）=0 | 冻结（判据原文非 Proposed） |
| 007 | Stop Accepted p95 ≤50 ms | Proposed 值冻结（Q10） |
| 008 | Physical Silence p95 ≤250 ms | Proposed 值冻结（Q10） |
| 009 | 无阈值；**报告格式 + 样本量冻结**（≥2 h + 干扰循环；报次数/小时与样本量） | 统计报告项（Q10） |
| 010 | 无阈值；**报告格式 + 样本量冻结**（3 音量 × 2 距离 × 10 句 = 60 次；报漏检/总数） | 统计报告项（Q10） |

冻结纪律（Q4）：上表随规格基线批准即冻结；正式跑分前 smoke 暴露明显偏离的，由项目负责人一次性确认调整并登记 `DEC-P6-00x`（时间戳先于数据）；正式跑分开始后不放宽，未达如实 FAIL。

**OQ-11 五指标映射表**（docs/05:306 五项测量；OQ-11 原文「各延迟与误触发阈值｜P6/P12 实测后冻结｜P6」，docs/13:82）：

| 指标 | 来源测试 | 处置（Q10） |
|---|---|---|
| Detection Latency | 002 | 有 Proposed 对应（p95≤300 ms）→ 冻结为 PASS 线 |
| Stop Accepted Latency | 007 | 有 Proposed 对应（p95≤50 ms）→ 冻结为 PASS 线 |
| Physical Silence Latency | 008 | 有 Proposed 对应（p95≤250 ms）→ 冻结为 PASS 线 |
| False Interruption Rate | 001（≤1 次/10 min，冻结）+ 009（有干扰） | 001 为 PASS 线；009 为观测报告项 |
| Missed Interruption Rate | 002（≤10%，冻结）+ 010（矩阵） | 002 为 PASS 线；010 为观测报告项 |

五项指标实测值产出即满足 P6 出口判据「TEST-BRG-001..010 PASS；五项指标有实测值」（`scripts/_data.py:11`）；OQ-11 关闭属实施期动作（docs/13 同步），本规格基线不改 docs/13。

## POC 对照测试


**非 Test ID**（行为断言补充口径）：为 [ADR-021](../adr/ADR-021-AEC-ENGINE-ROUTE.md) 终裁提供 OQ-07 数据，不作为验收判据来源；结果标注「非 TEST ID 评估证据」（沿 docs/21 MeloTTS 离线评估先例），存 `evidence/p6/`（Evidence ID 实测时分配）。

- **双路线同素材对比**：进程内 WebRTC APM 与 PipeWire `module-echo-cancel` 在完全相同条件下各跑一整轮——同目标机、同外放与音量档、同播放素材（固定 WAV 或 TTS 合成 zh 句集）、同采集链路与外部回采、同 zh-barge 插话子集（10 条真插话句 × 1 音量档 × 1 距离）；两轮严格串行（RK-12），每轮独立起进程，前后路由快照核对。
- **ERLE 测量方法**：远端单讲段（仅播放、无近端语音；窗口由账本 `wts_ns` 与外部回采时间对齐标出）。ERLE(t) = 10·log10( Σ mic² / Σ residual² )，100 ms 滑窗；mic = AEC 输入前原始采集，residual = AEC 处理后采集，同样本对齐。报告时序曲线、中位数与 p10，及收敛时间（ERLE 首次达「中位数 −3 dB」且持续 1 s，自 `reference_attached` 起算；对照 docs/05 收敛 10 s 线）。
- **回声残留误触发**：每路线各跑一轮 001 口径的 1×10 min 短轮（smoke 性质，不计入 001 判定）。
- **CPU / 集成成本**：audio-worker 全链路进程 CPU% 与每帧处理耗时（进程内计时）、RSS/PSS 增量（对照 docs/09 70 MB 预算）；可观测性与集成成本按 docs/22「POC 判据表」维度记录。

## zh-barge 语料规范


**40 条分布（Q9 冻结）**：

| 子集 | 条数 | 内容 | 用途 |
|---|---|---|---|
| `barge-true` | 20 | 真插话句：指令/疑问/短词（短句 2–6 字与整句 7–20 字覆盖），多距离音量实录 | 002（与同批人声合计 50 次）、010 矩阵取其中 10 条 |
| `barge-nonvoice` | 10 | 非语音干扰：咳嗽、键盘、杯碰、门声 | 009 干扰循环 |
| `barge-bg` | 10 | 背景人声/电视节目循环素材 | 009 干扰循环 |

- **清单入库、音频不入库**：文本清单与元数据（句 id、子集、时长、实录环境、sha256）入库 `evidence/p6/corpus/zh-barge.json`（沿 docs/21 清单先例）；实录 WAV 一律不入 git，持久盘路径约定 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge/`（禁 `/tmp`），文件名 `<subset>-<NN>-<take>.wav`，SHA-256 清单随报告。
- **实录环境**：目标机物理 HDA 外放（`alsa_output.pci-0000_03_00.6.analog-stereo`，docs/04:126）现场外放；干扰源与插话句**同批采集**（同一房间、同一采集链路、相邻时间窗），保证 009 的干扰与播放同场；录音设备、摆位与距离登记。人声由负责人/参与者朗读实录，**不用 TTS 合成**（避免合成语音自证插话检测，同 docs/21 规避 TTS→ASR 循环自证的原则）。
- **批准流程（Q2）**：素材**计划**（本节）随规格基线一并批准；**实录时间窗**到 P6.5 切片时另行确认（外放出声、设备独占串行，同 P5 E4 纪律）；条数/子集/实录环境的任何变更须先登记 `DEC-P6-00x` 再执行。

## 软件仿真模式（E3，非 E4）


负责人 2026-12-27 裁决（**DEC-P6-013**，见 `lifecycle/P6/04`）：「实际录制不便，用软件模拟」——以软件仿真声学回路替代目标机外放 + 外部回采完成首批 **E3** 演练与可复现验证。**软件仿真证据等级为 E3，不是 E4**；不改变本规范 `/TEST-BRG` 表的判据原文、阈值、样本量或设备项门槛，也不改变 docs/11 与验收矩阵的状态 token（TEST-BRG-003/007/008 保持 **BLOCKED**，001/002/009/010 保持 **PLANNED / NOT RUN**；仿真不得写 PASS，不得产出任何 E4 数字）。

- **仿真冻结（数据前）**：`evidence/p6/brg-e4-sim-freeze.json`（`schema=diis.brg-e4-sim-freeze.v1`，`dec=DEC-P6-013`，`evidence_level=E3`，`formal_e4=false`，`recorded_at=2026-12-27T08:47:35+08:00` 早于任何仿真数据）。阈值/仪器/样本量字段逐项复制正式 freeze（`evidence/p6/brg-e4-freeze.json`）且**未放宽**；仿真专用参数（null-sink 名称、loopback 延迟 5 ms、线性等效路径衰减 0.25 = −12.04 dB）只写在仿真 freeze 中，仿真未修改正式 freeze（正式 freeze 本次仅按 DEC-P6-010 于数据前 2026-12-27T00:52:38+08:00 重冻结 v10：新增 `tts_playback` 与能量/缺口调参字段；阈值/样本量未放宽）。
- **虚拟声学回路**：`diis-sim-playback`（自建 null-sink，harness 播放目标）→ `module-loopback`（`diis-sim-playback.monitor` → `diis-sim-mic`，`latency_msec=5`，单位增益）→ `diis-sim-mic`（自建 null-sink；capture source = `diis-sim-mic.monitor`）。近端注入 = `pw-play --target=0` + `pw-link` 自有端口到 `diis-sim-mic:playback_{FL,FR}`。模拟路径衰减 0.25 以线性等效施加于播放源电平（仿真 freeze `playback_tone_level=0.225=0.9×0.25`；不使用任何设备/流音量 API，不写持久音频配置）。目标机 WirePlumber 默认策略忽略显式 target：脚本以 `brg-e4-sim-relink.py` 只断开/重连**自有** `diis_barge_in_harness` 流端口，绝不碰物理默认 Sink/Source、默认路由、音量或他人 null-sink/模块；`trap` 仅卸载本次自建 module id 并核对前后模块集合/默认路由/只读音量/残留=0。
- **仿真语料（`zh-barge-sim`）**：持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/`（不入 git）；生成器 `scripts/acceptance/zh-barge-sim-gen.ts` 用**真实 ltvox TTS**（`diis-tts-ltvox-service`，engine=ltvox，48 kHz mono s16le）合成 `barge-true` 20 条，另以确定性合成信号生成 `barge-nonvoice` 10 条 + `barge-bg` 10 条；`takes.json` 标 `manifest_kind=simulation`、`simulation=true`、`evidence_level=E3`、`formal_e4=false`、`tts_synthesis_allowed=true`（实际值）、生成器版本/seed/参数。校验用 `zh-barge-verify.py --simulation --takes <takes.json> --audio-root <root>`；**不带 `--simulation` 拒收**，正式 `recorded` 真人规则（物理 HDA、`tts_synthesis_allowed=false`、`synthetic=false`）不变。仿真语料不得冒充 zh-barge 真人实录或写入 002/009/010 的 E4 轮次。
- **驱动与汇总（E3 标签）**：`scripts/acceptance/brg-e4-sim.sh --case 003|007-008|smoke [--summary-dir evidence/p6]`（亦 `npm run eval:brg:sim -- --case …`）。复用 `brg-e4-driver.ts` / `brg-e4.py` 的显式 `--simulation` 分支（正式 E4 路径行为不变）；汇总写 `evidence/p6/sim-<case>.json`，一律带 `env_level=E3-sim`、`evidence_level=E3`、`formal_e4=false`、`claims_e4_pass=false`、`verdict=SIM_PASS|SIM_FAIL|SIM_INFO`、`verdict_raw`。原始产物（WAV/JSONL/日志/治理快照）留持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/brg-sim/`，不入 git。
- **首批结论（EV-BRG-SIM-001）**：003 `auto_interrupts=0`、两入口 20/20 声学夹具确证与门控 `AEC_UNAVAILABLE`（显式停止静音 99.285 ms / 97.436 ms）；007-008 30 次（三档水位各 10 次）Stop Accepted p95=0.975 ms（≤50 ms 线）、Physical Silence p95=104.427 ms（≤250 ms 线）；smoke 音调 −34.63 dBFS / 静音 −120.0 dBFS。均为 **E3 仿真数字**，仅证明仿真管线可复现与阈值沿用，不替代 E4。
- **局限**：线性数字回路无房间声学/扬声器麦克风非线性/时钟漂移/环境噪声；近端为 TTS 或合成信号（非真人）；007/008 静音延迟含数字回路缓冲；结论不得与 E4 物理实测混比。

- **扩展（DEC-P6-014，E3，非 E4）**：`scripts/acceptance/brg-e4-sim.sh --case 001|002|003|007-008|009|010|smoke|all`（参数 `--corpus-root`/`--takes`/`--spl-json`/`--tts-service-bin`/`--tts-model-dir`/`--tts-pcm-dir`/`--trials-per-level`，亦 `npm run eval:brg:sim -- --case …`）。001/002/009/010 复用同一虚拟声学回路与真实 ltvox TTS 播放素材（`v10.tts_playback`），正式 v10 阈值/样本量/仪器从 `evidence/p6/brg-e4-freeze.json` **原样继承**（仿真 freeze 不复制、不放宽）；`zh-barge-sim` 扩至 130 takes（002 `take02`/`take03` = `take01` PCM 仿真副本；010 10 句×6 条件 = `take01` PCM 确定性 dB 缩放 −12/−6/0 dB × 0/−6 dB，`010-spl-sim.json` 为仿真等效 dB SPL、非声级计实测）。仿真链路同步修复：harness 在 `sink.start()` 前沿用小空闲窗（起播 `setPlaybackIdle(false)`、停止 `true`）以避免启动参考断流误触发 reset；`aec_reference_gap` 的 idle 仅由显式 `set_playback_idle(false)` 结束并重置参考锚点；单声道 `pw-play:output_MONO` 自有端口 relink；连续段静音确认等待 6 s（不改 007/008 prime-stop 默认 2 s）；连续段采集断点仅统计播放窗内（仅仿真口径；预播放流初始化/自有流 relink 不计，正式 E4 仍按 DEC-P6-009 捕获断点 0，预播放 disc 也计 FAIL）。结果见 [EV-BRG-SIM-002](../evidence/p6/EV-BRG-SIM-002.md) 与 `evidence/p6/sim-{001,002,009,010}.json`；状态 token 不变（001/002/009/010 仍 PLANNED / NOT RUN，均非 E4）。
- **汇总精简与治理字段**：入库 `evidence/p6/sim-*.json` 为精简汇总——保留全部顶层字段与每 cell/trial/segment 标量字段，`checks` 数组裁为 `checks_summary {total, passed, failed}` + `failed_checks`（失败检查名），完整 `checks` 随 raw 留持久盘（可用 `scripts/acceptance/brg_e4_trim_sim.py` 确定性重建精简版）；汇总在 governance 合并后顶层带 `isolation_ok`（bool）与 `runner_exit`（int），`verdict=SIM_PASS` 仅表示分析判定，治理失败时 `isolation_ok=false`/`runner_exit=1`（010 即此情形），机器消费者须同时读取这两个字段。
- **执行顺序**：`brg-e4-sim.sh --case all` 在任一 case 非 0 退出时即停（002 `SIM_FAIL` 会阻断后续 010/009）；应按 case 逐个执行，002 `SIM_FAIL` 不阻断后续 case。

## NOT COVERED 登记


沿 P3 Profile U 先例（ADR-017：显式标注、禁止裸沉默）：

- **耳机低回声路径自动插话增量用例：NOT COVERED (no hardware)**——目标机无 USB 声卡/耳机载体（RK-18「P6 耳机低回声自动插话增量用例亦受硬件限制」）；OQ-08（「经实测低回声的耳机路径能否作为独立保护策略放开自动插话」，docs/13:79）保持 **Open** 留待硬件；不做虚拟节点替代（E3 不冒充 E4）；采购 USB 声卡/耳机为负责人可选动作，不阻塞 P6 主线（Q8）。补得硬件后补跑增量用例，披露口径同 Profile U（P13 Known Issues）。

## 报告口径


误触发和延迟报告（P6 交付物，`scripts/_data.py:11`）必含表：

1. **测试验收总表**：TEST-BRG-001..010 状态、Evidence ID（实测分配）、E3/E4 等级、关键数字与判据对照、阈值冻结状态说明；
2. **五指标表**：OQ-11 映射五指标实测值（p50/p95、次数/小时、漏检/总数）与冻结 PASS 线对照；
3. **截流与账本表**：`discarded_unwritten`/`drain_zero_frames` 计数、恒等式核对违例数、stop accepted → 静音点延迟分布；
4. **AEC 路线 POC 表**：双路线 ERLE/收敛/CPU/可观测性/集成成本对照（标注非 Test ID）；
5. **误触发与漏检明细**：每次 interrupt/漏检事件的时刻、reason、素材上下文（可人工复核）；
6. **披露表**：OQ-08 NOT COVERED、回声残留风险、路线估计口径（如选路线 B 的 `CONVERGED (estimated)`）。

## 证据采集与人工复核


自动化方式沿用 docs/11 十条相同原文：001-003、007-010「脚本采集指标，人工复核证据」；004-006「自动化测试（CI）」。

- **每轮原始证据**（持久盘，不入 git）：账本 JSONL（含 `wts_ns`/generation/`discarded_unwritten`）、观测流 JSONL（逐帧 `AecObservation` + 门控输出 reason）、外部回采 WAV、控制通道日志（stop 命令发出时刻与 StopReceipt 原文）、环境快照（默认 sink/source、路由快照、`pgrep` 结果、内存/CPU 快照）。
- **每轮汇总 JSON**（随 Evidence 记录入库）：样本量、各延迟 p50/p95、误打断/漏检计数、恒等式核对违例数、阈值对照与判定。
- **人工复核**：误触发与漏检事件**全量**由负责人听回采录音复核（确认是真插话/真误触发而非测量伪差）；其余事件按 ≥10% 抽听；复核结论与签名记入 Evidence 记录（`evidence/p6/EV-BRG-*.md`，实测分配时创建并登记 docs/13）。

## 运行隔离与清理纪律


- **串行纪律（RK-12）**：E4 物理播放、POC 轮、离线评估一律串行；E4 前 `pgrep` 确认评估进程退出（沿 `tts-e4-preflight.sh` 的 `e4_run_driver`）；009 的 ≥2 h 长时轮独占时间窗。
- **PipeWire 边界**：绑定稳定 `node.name`（运行时查询，禁数字 id）；不创建、卸载或修改他人音频节点；路线 B POC 的模块加载/卸载前后快照核对默认路由还原、残留测试节点/模块=0（沿 ADR-017 Profile V 纪律）；持久系统配置改动须先获批准（`generate.py:62`）。
- **清理**：所有脚本退出路径（含 `SIGINT`/`SIGTERM`/`trap`）回收 harness 与回采录制进程；回采 WAV 与语料留持久盘不入 git；socket/临时目录（0700）删除。
- **诚实性边界**：全部数字只来自本口径实测；人工复核与盲听类记录只来自负责人本人录入；E3 轮不产出任何 E4 数字；FAIL 如实登记不美化。
