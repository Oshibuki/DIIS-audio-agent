# P6 AEC 与 Barge-in — Implementation Log

> 文档版本 0.3.1 ｜ 状态：In Progress ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [记录](#记录)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | P6 实施工单代理（切片逐条记录） |
| 关联任务 | P6.1; P6.2; P6.3; P6.4; P6.5 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | 见下方「记录」表（切片逐条追加） |

## 记录

本阶段进行中；切片记录按落盘顺序追加如下。

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | P6-V5 sink 快速排空截流模式与 `discarded_unwritten` 账本（#74） | `native/audio-worker/core/playback_driver.{h,cpp}`（追加截流模式/账本列，既有类行为不变）、`native/audio-worker/core/playback_drain_gate.{h,cpp}`（新建）、`native/audio-worker/core/pipewire_playback_sink.{h,cpp}`（仅追加截流触发接缝）、`native/audio-worker/tests/playback_cutoff_tests.cpp`（新建）、`native/audio-worker/CMakeLists.txt` | stop 接受后 sink 停止从 staging ring 取帧，驻留帧按 generation 分类弃置（旧代→`discarded_stale_frames`，活跃代→`discarded_unwritten`）且不产生已写出账本行；排空期零填充记独立 `drain_zero_frames`（不与 `startup_zero`/`underrun`/`tail_zero` 混计），排空完成记 `drain_complete_ns` 并停流；恒等式 `submitted = written + discarded_stale + discarded_unwritten` 精确成立；截流开关可配，未触发时保持 P5 默认行为；P3 冻结件零改动 | ctest `diis_playback_cutoff_tests` 7 例 + `diis_playback_driver_tests` 11 例全过（E3）；合成时钟断言 stop→静音 ≤ 一个 1024 样本设备量子（21,333,333 ns，仅 E3 模型，不声称 E4/TEST-BRG-008）；`DIIS_BUILD_PIPEWIRE_BACKEND=ON` 编译通过；`npm run check` 通过 | 本切片提交 |

### P6-V5 偏差与决策

1. **新 TU 命名**：沿用 `docs/22` 新增件清单的 `playback_drain_gate.{h,cpp}`（落 `native/audio-worker/core/`，编入 `diis_audio_core`，PipeWire-free 可测层）；`PlaybackSinkCore` 追加截流状态与账本列，默认路径（未调用 `request_cutoff()`/`trigger()`）与 P5 行为逐位一致。
2. **`discarded_unwritten` 记账口径**：已写出账本行只在设备写出瞬间产生，被截流弃置的帧不产生行，因此 `discarded_unwritten` 作为账本汇总列（核心计数器）而非行字段；恒等式按 `docs/22` 扩展为 `submitted = written (ledger rows) + discarded_stale_frames + discarded_unwritten`。sink 已 pop 但尚未写出的部分帧（pending）在截流时放弃并计入 `discarded_unwritten`，以保持恒等式精确。
3. **零填充分类**：截流排空期的零填充只计入独立 `drain_zero_frames`（10 ms 帧单位向上取整），不触碰既有 `record_underrun` 的 EOS/tail_zero 分类；`startup_zero`/`underrun`/`tail_zero` 语义与计数不变。
4. **截流开关与触发**：`PlaybackDrainGateConfig{enabled=true, device_quantum_samples=1024}`；`trigger()` 仅在 `PlaybackController::explicit_stop()` 已接受（`StopAccepted`）且开关打开时武装截流标志（原子），幂等保留首次 `accepted_ns`。`PipeWirePlaybackSink::trigger_cutoff()` 为唯一触发接缝，未调用即默认行为；在 process 回调（单一 ring 消费者）激活截流并排空，完成时记录 `drain_complete_ns` 并停流。
5. **E3 口径边界**：合成时钟断言仅验证模型侧「stop→零填充排空 ≤ 一个设备量子」，按 CODING_STANDARDS §8 不冒充 E4 物理静音测量；TEST-BRG-008 仍为目标机外部回采 E4 证据，本切片不改 `docs/11`/矩阵状态。
6. **P3 冻结件零改动**：`playback_controller.*`、`frame_ring.*`、`pipewire_device_backend.*` 在 `p6/v5` diff 中零变更；未改 `schemas/` 与 `tts_tests.cpp`。
