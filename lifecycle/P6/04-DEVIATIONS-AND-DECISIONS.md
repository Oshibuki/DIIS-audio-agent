# P6 AEC 与 Barge-in — Deviations And Decisions

> 文档版本 0.3.2 ｜ 状态：In Progress ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [偏差与决策](#偏差与决策)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | AI 实施流水线（P6-V1 起登记；P6 子工单 #70–#80） |
| 关联任务 | P6.1; P6.2; P6.3; P6.4; P6.5 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | N/A |

## 偏差与决策

| ID | 偏差 | 原因 | ADR | 批准人 |
|---|---|---|---|---|
| DEC-P6-005 | **P6-V8（#77）E4 外部回采仪器与阈值冻结（修订 2，数据前冻结）**：2026-12-27T00:12:48+08:00（早于任何有效正式数据）冻结：外部回采=运行时查询 HDA 采集源（物理麦克风边界）；度量=每 10 ms 帧 Hann 窗 Goertzel 在 **4 kHz** 播放探测频率的电平 dBFS（宽带 RMS 同步记录不作判定量；本机低用户音量下宽带环境底噪不可分）；`external_loopback_threshold_dbfs=-54.0`、保持 5 帧（50 ms，确认帧为保守点同时记 onset）、`tone_present_dbfs=-52.0`、`stimulus_probe_hz=3000`/`stimulus_present_dbfs=-56.0`；水位 low/mid/high prime=40/110/195 帧、各 10 次共 30 次；007 p95≤50 ms、008 p95≤250 ms 按 docs/23 Q10 冻结**未放宽**；`evidence/p6/brg-e4-freeze.json`。校准 `probe4k-20261227-001234`（不计分）：探测 −48.09..−47.22、静音 max −60.72 dBFS、静音 confirmed 146–164 ms | docs/23 Q4/Q10 阈值与仪器须跑前冻结；原 2 kHz 标定因外部音量 0.07→0.03→0.01 变化与首版缓冲抖动修订替代（旧编号 DEC-P6-002 已由 V4 使用） | docs/23；ADR-004 | 主 agent（BLOCKED 裁决 2026-12-27） |
| DEC-P6-006 | **P6-V8 TEST-BRG-003 近端声学夹具口径**：每会话 20 次激励=脚本生成 3 kHz/250 ms/幅度 0.9 声学脉冲经同一物理默认 Sink 播放、HDA 外部回采 3 kHz 探测 ≥−56 dBFS 且 ≥3 帧确证到达麦端；非真人朗读（zh-barge 实录与 002 归 V10/P6.5）；判据聚焦 AEC 关闭时门控 `AEC_UNAVAILABLE`、自动打断=0、显式停止有效（Web 控制台 + CLI 双入口） | 无真人在场且不得用合成语音自证插话检测；保护性判据不依赖语音识别 | docs/23 | 主 agent |
| DEC-P6-007 | **P6-V8 fast-drain 预排队上限（`PipeWirePlaybackSinkConfig.max_buffer_bytes`）**：P5 sink 默认 pw_buffer max=49152 B 使 stop 前预排队 ~250 ms、物理静音实测 ~272 ms；新增可选 `max_buffer_bytes`（默认 0，P5 行为不变），harness 设 4096 B（一个 1024 样本量子）且每个 pw_buffer 填满该量子（首版仅按 256 B requested 提示填充引入播放抖动，已替代并以 monitor 录波确认稳定）；校准 probe 静音 confirmed 146–164 ms | TEST-BRG-008 物理静音 ≤250 ms 须 fast-drain 及时到达设备缓冲边界；P5 默认路径零回归 | ADR-020；docs/22 §Sink 快速排空截流模式 | 主 agent |
| DEC-P6-002 | **P6-V4 POC 参数标定与测量口径冻结（#73，数据前冻结）**：2026-12-26T23:42:42+08:00（10 min 短轮启动 23:42:58+08 之前）冻结：能量双阈值 `-40/-50 dBFS`（10 dB 滞回）、参考活跃 `-45 dBFS`/保持 3 帧、`min_near_end_ms=150`；路线 A `min_converged_frames=50`、`min_erle_db=3.0`、`convergence_timeout_frames=1000`（10 s）；路线 B 估计窗 `estimated_min_converged_frames=500`（5 s，依据 20 s 双路线数据外部 ERLE 稳定点 5550 ms 标定）、`convergence_timeout_frames=1000`、残差收敛门 `-45 dBFS`、退化门 `-35 dBFS`、退化窗 100 帧、`min_reference_active_frames=20`；帧几何 48 kHz/2 ch/480 samples/10 ms。测量口径：同素材同受控 null-sink 回环、100 ms 滑窗外部 ERLE；物理声学路径与 zh-barge 实录 NOT COVERED，结果非 TEST ID。 | 工单 #73 Acceptance；OQ-07 POC 需要可证伪的统一标定；数据见 EV-BRG-POC-001 | ADR-021 | 项目负责人（P6 实施流水线按 Q1/Q4 常任授权记录） |
| DEC-P6-003 | **OQ-07 AEC 引擎路线终裁（#73，数据后裁决）**：基于 [EV-BRG-POC-001](../../evidence/p6/EV-BRG-POC-001.md)（20 s 双路线同素材 POC 2026-12-26T15:41:53Z–15:42:23Z + 60 s 连续三轮纯回声 smoke 2026-12-26T15:54:34Z–15:55:45Z；10 min 尝试受共享桌面采集断点影响不采用）选择**路线 A 进程内 WebRTC APM**为验收链路 AEC 引擎；**路线 B PipeWire `module-echo-cancel` 落选**、保留为 POC-only 对照适配器（零新依赖、运行期加载/卸载零残留、受控回环外部 ERLE 中位 80.10 dB 高于 A 36.33 dB，但 health 仅估计且必须标注 `(estimated)`、near_end 能量单源、估计收敛 4990 ms 与外部 ERLE 5550 ms 存在口径差、DSP 在 pipewire-pulse 图内且依赖图路由/系统配置审批边界）；路线 A health 直读 APM 内部状态（ERLE/divergent/residual_echo_likelihood）、near_end VAD+能量双源、可确定性 CI、外部 ERLE 中位 36.33 dB/外部 ERLE 收敛 1250 ms/APM 内部健康收敛 2300 ms。裁决时间晚于数据完成时间（数据先说）；[ADR-021](../../adr/ADR-021-AEC-ENGINE-ROUTE.md) 改 Accepted；docs/13 OQ-07 只更新进展段，OQ 表保持 Open 至 P6 门禁签字（#80）。 | OQ-07 终裁数据要求（docs/22 POC 判据表、docs/23 POC 对照测试）；OQ-07 核心问题为收敛状态可观测性 | ADR-021 | 项目负责人（P6 实施流水线按 Q1 常任授权记录） |
| DEC-P6-004 | **路线 B 运行期加载与 POC 测量口径偏差（#73）**：① 运行期加载使用 `pactl load-module module-echo-cancel ...`（映射到同一 PipeWire `libpipewire-module-echo-cancel.so`，返回数字 module id 供 `pactl unload-module`），原因是一次性 `pw-cli load-module` 的模块属于客户端本地上下文、pw-cli 退出即销毁；`pactl` 为 pipewire-pulse 既有组件（零新依赖），前后快照 diff 仍断言默认路由还原/零残留/867 配置文件零写入。② 路线 B 适配器 `process(capture)` 接收已由模块处理后的 cleaned 流并原样返回，`pushReference` 只用于参考活跃与残差估计（真实参考在 PipeWire 图中送入模块虚拟 sink）；health 为估计口径，`health_is_estimated()`/`health_label()`/`health_basis()` 强制标注 `(estimated)`；模块无 VAD，near_end 能量单源，估计残差对参考活跃帧计数（强近端/残差不可区分处保守取 residual 不误判回声）。③ 受控 null-sink 回环不等同物理声学路径；路线 A 回放参考保留 20 ms 名义声学延迟（null-sink 回环约 2 ms 低于 WebRTC AEC3 稳定延迟范围）；素材为确定性合成非 zh-barge 实录；60 s 连续三轮 smoke 仅作连续性/误打断 smoke（0/7530），10 min 尝试因共享桌面采集断点（约 465–469 s lag −256/−768 样本、pilot2 漂移 1536）不采用，正式 001 仍 NOT RUN 归 #79；物理声学路径、zh-barge 实录、TEST-BRG 正式判定与 OQ-08 均 NOT COVERED。 | 工单 #73 红线（不改系统配置/零新依赖/POC 纪律）与诚实性边界（CODING_STANDARDS §6/§8） | ADR-021、ADR-017 | 项目负责人（P6 实施流水线按 Q1 常任授权记录） |
| DEC-P6-001 | **P5 遗留 `diis_tts_tests` 线程竞态根因修复（#70，非止血）**：① `TtsSession::close()/cancel()/start_pending_job()` 在原实现中于谓词互斥锁 `mutex_` 之外 `notify_all()`，通知可落在 worker/看门狗「谓词求值→阻塞」窗口内丢失，`join()` 零 CPU 挂死；改为持 `mutex_` 发布谓词并通知。② `FakeTtsEngine::parkAtSinkFault()` 进入停驻点即重置 `fault_released_=false`，早到 `releaseSinkFault()`/`on_session_terminating()` 被覆盖；改为粘性 release 闩锁（一次释放/teardown 后不再阻塞），`sinkFaultCount()` 加锁消除跨线程数据竞争。③ `replacement_of_a_finished_zero_audio_attempt_requeues_the_snapshot` 直接断言瞬时 `queued_segment_count==1` 与 worker 调度竞态；改为按服务协议 `start_pending_job()` 后断言替换快照运行到唯一 `segment_done`（零音频、`revision_replaced_count==1`，不降断言）。新增确定性回归 `release_before_park_is_not_lost`、`close_joins_promptly_across_repeated_teardowns` | P5 遗留竞态在 P6 入口实测复现：ctest `--timeout 300` 仅封顶止血（e04b6b4），挂死与调度竞态仍可发生；spec #69 User Story 29 要求在 P6 实施期登记 DEC 并修复根因 | ADR-020 决策 4（会话终止/`-15` 三态）；CODING_STANDARDS §4（teardown 不得泄漏/挂死） | 项目负责人（spec #69 User Story 29 授权登记并修复；待 P6 门禁签字复核） |
