# Barge-in 测试规范

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原则与证据等级](#原则与证据等级) · [TEST-BRG 逐条细化](#test-brg-逐条细化) · [阈值冻结与 OQ-11 映射](#阈值冻结与-oq-11-映射) · [POC 对照测试](#poc-对照测试) · [zh-barge 语料规范](#zh-barge-语料规范) · [NOT COVERED 登记](#not-covered-登记) · [报告口径](#报告口径) · [证据采集与人工复核](#证据采集与人工复核) · [运行隔离与清理纪律](#运行隔离与清理纪律)


## 范围


本文冻结 P6 `TEST-BRG-001..010` 的执行口径、E3/E4 分道、测量方法与仪器、阈值冻结表、AEC 路线 POC 对照口径与 zh-barge 语料规范。判据原文以 [docs/11](11-ACCEPTANCE-TEST-SPECIFICATION.md) §Barge-in（:488-638，同步于 `scripts/_data.py:53-62`）为唯一权威且已冻结——本规范**只做判据细化与分道标注，不改 ID、不重命名、不改判据文字**（AGENTS.md 硬规则）。**未按本文口径测得的数字不得写入误触发和延迟报告**，不同轮次结果不可混比。设计见 [docs/22](22-AEC-PROTECTED-BARGE-IN-DESIGN.md)，引擎路线裁决见 [ADR-021](../adr/ADR-021-AEC-ENGINE-ROUTE.md)（Proposed）。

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
| 004 Reference Gap | 自动打断=0（docs/11:544） | **E3/CI** | fake 采集后端 + 注入参考缺口（断流 ≥200 ms 窗口），缺口期投递 NEAR_END 证据调用门控 | 断言 `interrupt=false`、reason=REFERENCE_GAP；AEC 机走 `CONVERGED→DEGRADED→ADAPTING(reset)` |
| 005 Near-end Unknown | 打断=0（docs/11:559） | **E3/CI** | 构造 `AecObservation{near_end:"UNKNOWN"}`（其余字段合法）调用门控 | 断言 `interrupt=false`、reason=NEAR_END_UNKNOWN |
| 006 Reverse Generation Mismatch | 打断=0（docs/11:574） | **E3/CI** | AEC `reset`（reverse_generation+1）后投递旧 reverse_generation 证据 | 断言 `interrupt=false`、reason=REVERSE_GENERATION_MISMATCH；补 generation 过滤行为测试（旧代帧不进账本） |
| 007 Stop Accepted | p95≤50 ms（Proposed）（docs/11:589） | E4 | 播放中发 stop **≥30 次**，分布于低/中/高 staging 水位各 ≥10 次；stop 经控制通道（Web 控制台或 CLI，来源登记 `non_voice_confirmation`） | Stop Accepted Latency = 控制通道发出命令时刻 → `StopReceipt.accepted_ns`（同一单调时钟）；回执字段完备性（含 `submitted_frontier` 与账本末行 `end_sample` 核对）=100%；报 p50/p95 |
| 008 Physical Silence | p95≤250 ms（Proposed）（docs/11:604） | E4 | **截流（fast-drain）启用后**，与 007 同批 ≥30 次 stop；外部回采通道全程录制 | Physical Silence Latency = `accepted_ns` → 外部回采静音点（RMS 阈值 + 持续 ≥50 ms）；accepted 与静音**分别记录**（docs/05 规则 6）；附 `discarded_unwritten`/`drain_zero_frames` 计数与恒等式 `submitted=账本+discarded_stale+discarded_unwritten` 核对（违例=0） |
| 009 False Interruption Rate | 报告次数/小时与样本量（docs/11:619） | E4 | **≥2 h 连续播放 + 干扰语料循环**（干扰源 = zh-barge 非语音 10 条 + 背景人声 10 条，与插话句同批实录、不入库；循环播放，环境登记），全程无真插话 | 统计报告项，**无 PASS 阈值**：按 30 min 分段报 {interrupt 次数、reason 分布、播放段数、干扰循环圈数} + 总次数/小时与总样本量（播放小时数、循环圈数）；数据入 OQ-11 观测值。与 001 独立不混（001 无干扰硬阈值，009 有干扰统计） |
| 010 Missed Interruption Rate | 报告漏检/总数（docs/11:634） | E4 | **3 音量 × 2 距离 × 10 句 = 60 次**插话矩阵（10 句取 zh-barge 真插话句；音量低/中/高档以声级计 dB 值登记，距离 0.5 m / 2 m） | 统计报告项，**无 PASS 阈值**：60 格矩阵表（句 id、音量档、距离、是否检出、检测延迟 ms）+ 漏检/60 与分档漏检率；数据入 OQ-11 观测值与 AEC 路线 POC 对照 |

现状登记：十条 `结果状态 | PLANNED`、`Evidence ID | 待分配`（docs/11:502-638、`tests/acceptance-test-matrix.md:48-57`）；Evidence ID 实测分配时创建并登记 docs/13，规格阶段不预造编号。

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
