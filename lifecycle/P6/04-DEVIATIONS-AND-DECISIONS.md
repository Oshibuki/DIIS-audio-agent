# P6 AEC 与 Barge-in — Deviations And Decisions

> 文档版本 0.3.1 ｜ 状态：In Progress ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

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
| DEC-P6-001 | **P5 遗留 `diis_tts_tests` 线程竞态根因修复（#70，非止血）**：① `TtsSession::close()/cancel()/start_pending_job()` 在原实现中于谓词互斥锁 `mutex_` 之外 `notify_all()`，通知可落在 worker/看门狗「谓词求值→阻塞」窗口内丢失，`join()` 零 CPU 挂死；改为持 `mutex_` 发布谓词并通知。② `FakeTtsEngine::parkAtSinkFault()` 进入停驻点即重置 `fault_released_=false`，早到 `releaseSinkFault()`/`on_session_terminating()` 被覆盖；改为粘性 release 闩锁（一次释放/teardown 后不再阻塞），`sinkFaultCount()` 加锁消除跨线程数据竞争。③ `replacement_of_a_finished_zero_audio_attempt_requeues_the_snapshot` 直接断言瞬时 `queued_segment_count==1` 与 worker 调度竞态；改为按服务协议 `start_pending_job()` 后断言替换快照运行到唯一 `segment_done`（零音频、`revision_replaced_count==1`，不降断言）。新增确定性回归 `release_before_park_is_not_lost`、`close_joins_promptly_across_repeated_teardowns` | P5 遗留竞态在 P6 入口实测复现：ctest `--timeout 300` 仅封顶止血（e04b6b4），挂死与调度竞态仍可发生；spec #69 User Story 29 要求在 P6 实施期登记 DEC 并修复根因 | ADR-020 决策 4（会话终止/`-15` 三态）；CODING_STANDARDS §4（teardown 不得泄漏/挂死） | 项目负责人（spec #69 User Story 29 授权登记并修复；待 P6 门禁签字复核） |
