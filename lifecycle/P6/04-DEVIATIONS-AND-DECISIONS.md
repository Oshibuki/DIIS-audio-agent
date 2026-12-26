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
| DEC-P6-001 | **P5 遗留 `diis_tts_tests` 线程竞态根因修复（#70，非止血）**：① `TtsSession::close()/cancel()/start_pending_job()` 在原实现中于谓词互斥锁 `mutex_` 之外 `notify_all()`，通知可落在 worker/看门狗「谓词求值→阻塞」窗口内丢失，`join()` 零 CPU 挂死；改为持 `mutex_` 发布谓词并通知。② `FakeTtsEngine::parkAtSinkFault()` 进入停驻点即重置 `fault_released_=false`，早到 `releaseSinkFault()`/`on_session_terminating()` 被覆盖；改为粘性 release 闩锁（一次释放/teardown 后不再阻塞），`sinkFaultCount()` 加锁消除跨线程数据竞争。③ `replacement_of_a_finished_zero_audio_attempt_requeues_the_snapshot` 直接断言瞬时 `queued_segment_count==1` 与 worker 调度竞态；改为按服务协议 `start_pending_job()` 后断言替换快照运行到唯一 `segment_done`（零音频、`revision_replaced_count==1`，不降断言）。新增确定性回归 `release_before_park_is_not_lost`、`close_joins_promptly_across_repeated_teardowns` | P5 遗留竞态在 P6 入口实测复现：ctest `--timeout 300` 仅封顶止血（e04b6b4），挂死与调度竞态仍可发生；spec #69 User Story 29 要求在 P6 实施期登记 DEC 并修复根因 | ADR-020 决策 4（会话终止/`-15` 三态）；CODING_STANDARDS §4（teardown 不得泄漏/挂死） | 项目负责人（spec #69 User Story 29 授权登记并修复；待 P6 门禁签字复核） |
