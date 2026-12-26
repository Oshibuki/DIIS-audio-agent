# P6 AEC 与 Barge-in — Implementation Log

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [记录](#记录)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | 未指派 |
| 关联任务 | P6.1; P6.2; P6.3; P6.4; P6.5 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | N/A |

## 记录

本阶段尚未开始。

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| N/A | N/A | N/A | N/A | N/A | N/A |

## P6-V2（#71）：参考信号 tee、`reference_generation` 绑定与 Reference Gap 检测

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | P6-V2 #71 参考 tee / 代次作废 / 缺口检测 | `native/audio-worker/core/playback_driver.{h,cpp}`（仅追加可选写出观察者钩子）、新增 `core/aec_reference_tap.{h,cpp}`、`core/aec_reference_gap.{h,cpp}`、`tests/aec_reference_tests.cpp`、`native/audio-worker/CMakeLists.txt` | 工单 #71 全部 Acceptance | 设备写出瞬间可复制参考 PCM 并携带账本行元数据；缺口检测产出 `reference_gap`；P3 冻结件零改动 | 见 p6/v2 提交 |

1. **写出点钩子（不改 P3 冻结件）**：`PlaybackSinkCore` 追加可选 `WriteObserver`（`set_write_observer/clear_write_observer/has_write_observer`），在 `mark_written` 记账之后以只读 PCM 视图 + 账本行 `PlaybackLedgerEntry` 调用；未安装观察者时路径与 P5 完全一致（不回调、不复制）。观察者启用时 `next_output_frame` 额外保存一份完整帧快照，原因：`PipeWirePlaybackSink::fill_from_core` 在分片（quantum 1024 非 1920 整倍数）时会对 `pending` 做 memmove/缩短，`mark_written` 入参只剩偏移后的尾部，不能作为参考 PCM；关闭观察者即恢复零拷贝。`PlaybackController`/`FrameRing`/`PipeWireDeviceBackend` 零改动（`git diff --stat 8db430a -- ...` 为空）。
2. **Reference tee（`aec_reference_tap.*`）**：`AecReferenceTap` 实现写观察者；开关默认 **OFF**（`AecReferenceTapConfig.enabled=false`，attach 时不安装观察者 → 零拷贝零回调）；开启时在 `mark_written` 瞬间将 PCM 复制进预分配有界队列（默认 64 帧 = 640 ms，满则丢最旧并计 `overflow_frames`），并覆盖账本行元数据：`generation/sequence/start_sample/end_sample`（写游标）与 `written_ns`，与输出账本样本级对齐。`ReferenceFrame` 为自持有 PCM 副本，供 `AECProvider::pushReference`。
3. **`reference_generation` 与旧代作废**：`reference_generation()` 直接读 P5 `playback_generation` 原子（不新造代次）；`sync_generation()`（`pop()` 与下一次写出亦隐式同步）检测推进后记录 `last_invalidated_generation`、`generation_switches`，清除队列中旧代参考并计 `invalidated_frames`；开关后由旧代 pop 的帧在写出时若代次已变则拒收计 `stale_writeout_frames`。消费方以参考帧 `header.generation` 填 `AecObservation.reverse_generation`，V1 门控据此走 `REVERSE_GENERATION_MISMATCH`（TEST-BRG-006）。
4. **Reference Gap 检测（`aec_reference_gap.*`）**：`ReferenceGapDetector` 以采集帧（10 ms）为采样时钟，`on_reference_written` 喂写出事件：
   - 阈值参数化于 `ReferenceGapConfig`：默认 `max_missing_frames=20`（20 帧/200 ms，docs/22 §参考信号链路规则 1）、`max_drift_ns=100 ms`（规则 3 对齐窗漂移）、`gap_on_capture_discontinuity=true`（规则 2）、`gap_after_reset=true`（规则 4）。默认值在头文件注释与本节文档化。
   - 写出断档：采集连续 >`max_missing_frames` 帧无写出行 → `reference_gap=true`；写出行恢复 → `on_reference_written` 立即清除 `reference_gap` 并重置缺帧计数（`gap_episodes` 记一次）。
   - 采集 discontinuity / 采集 generation 变化、AEC reset 后首个参考帧前 → gap；`set_playback_idle(true)` 在 EOS/启动零填充窗口暂停断档与漂移计数（不清除已有 gap）。
   - 偏差：规则 3 的"对齐窗漂移"按相对基线偏移变化解释（`max_drift_ns` 可配 0 关闭）；依据仅 docs/22 一句表述，若后续 AEC 适配器固化更精确口径再调整。
5. **测试（`diis_aec_reference_tests`，7 例，CI 无设备依赖）**：样本级对齐（逐字节 PCM + 写游标/`written_ns`/generation/sequence 与账本逐行一致）、分片 memmove 后仍交付完整 PCM、tee 关闭零复制且运行期可开关、代次推进/队列旧代作废/stale 写出拒收、合成帧流写出断档→gap 与恢复→false、默认 20 帧与参数化阈值、discontinuity/reset/drift/idle。另重跑 `diis_playback_driver_tests` 11 例无回归。
6. **验证**：`cmake --build` + 直接运行 `diis_aec_reference_tests`（7/7 PASS）与 `diis_playback_driver_tests`（11/11 PASS）；全套 native ctest 与 `npm run check` 结果见本切片汇报（由主代理复验）。P3 冻结件 diff 为空。
