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
| 2026-12-26 | **P6-V1（#70）门控决策核心与 Fake AEC 适配器**：`AecObservation` C++ 镜像（health/near_end/reference_gap/reverse_generation/near_end_duration_ms）+ 域校验（`reverse_generation>=0`、`near_end_duration_ms>=0`）；`decideBargeIn(obs,ctx)` 纯函数实现冻结 `TurnDecisionProvider` 语义，9 枚举全判决；判决优先级逐字取 docs/22 §门控与状态机判决表（= `src/core/barge-in.ts` fail-closed 顺序）：`NOT_PLAYING > AEC_UNAVAILABLE > AEC_NOT_CONVERGED > REFERENCE_GAP > REVERSE_GENERATION_MISMATCH > NEAR_END_UNKNOWN > NO_NEAR_END > TOO_SHORT > OK`；冻结 `AECProvider` 接缝与 `FakeAecProvider`（pushReference/process/reset + readonly id，可注入 observation、可编程 reset handler）；E3 单测 `diis_aec_tests` 覆盖 TEST-BRG-004/005/006、9 种 reason 全表驱动、playing=false/TOO_SHORT/ADAPTING+DEGRADED/NEAR_END、判决顺序与边界；顺带 DEC-P6-001 根因修复 `diis_tts_tests` park/join 挂死与调度竞态 | `native/audio-worker/core/{aec_observation.h,aec_observation.cpp,aec_decision.h,aec_decision.cpp,aec_provider.h,fake_aec_provider.h,fake_aec_provider.cpp}`、`native/audio-worker/tests/aec_tests.cpp`、`native/audio-worker/CMakeLists.txt`、`native/services/tts-ltvox/{session.cpp,fake_engine.h,fake_engine.cpp,tests/tts_tests.cpp}`、`lifecycle/P6/{02-IMPLEMENTATION-LOG.md,04-DEVIATIONS-AND-DECISIONS.md}` | P6 门控引擎无关核心落地，为 #71 参考 tee、#72/#73 AEC 适配与 #76 状态机接线提供 `AecObservation`/`AECProvider`/`decideBargeIn` 接缝；冻结 schema 与 P3 冻结件零改动；`diis_tts_tests` 48 例连跑 3 次零失败 | TEST-BRG-004/005/006 E3 自动化证据就绪（`diis_aec_tests` 9 例）；`diis_tts_tests` 48 例（含新增 2 例确定性回归）稳定；`npm run check` 与 native ctest 全绿 | 本地提交 `p6/v1`（`eee6c49` + 集成分支合并） |
| 2026-12-26 | P6-V5 sink 快速排空截流模式与 `discarded_unwritten` 账本（#74） | `native/audio-worker/core/playback_driver.{h,cpp}`（追加截流模式/账本列，既有类行为不变）、`native/audio-worker/core/playback_drain_gate.{h,cpp}`（新建）、`native/audio-worker/core/pipewire_playback_sink.{h,cpp}`（仅追加截流触发接缝）、`native/audio-worker/tests/playback_cutoff_tests.cpp`（新建）、`native/audio-worker/CMakeLists.txt` | stop 接受后 sink 停止从 staging ring 取帧，驻留帧按 generation 分类弃置（旧代→`discarded_stale_frames`，活跃代→`discarded_unwritten`）且不产生已写出账本行；排空期零填充记独立 `drain_zero_frames`（不与 `startup_zero`/`underrun`/`tail_zero` 混计），排空完成记 `drain_complete_ns` 并停流；恒等式 `submitted = written + discarded_stale + discarded_unwritten` 精确成立；截流开关可配，未触发时保持 P5 默认行为；P3 冻结件零改动 | ctest `diis_playback_cutoff_tests` 7 例 + `diis_playback_driver_tests` 11 例全过（E3）；合成时钟断言 stop→静音 ≤ 一个 1024 样本设备量子（21,333,333 ns，仅 E3 模型，不声称 E4/TEST-BRG-008）；`DIIS_BUILD_PIPEWIRE_BACKEND=ON` 编译通过；`npm run check` 通过 | 本切片提交 |
| 2026-12-26 | P6-V9 zh-barge 语料计划落地（#78）：40 条清单文本（20 真插话 + 10 非语音 + 10 背景人声/电视）、录音脚本（物理 HDA 外放条件/持久盘/断点续录/合成占位 smoke）、checklist/takes JSON Schema 与校验器、python 单测 | `evidence/p6/corpus/zh-barge.json`、`evidence/p6/corpus/zh-barge-{checklist,takes}.schema.json`、`scripts/acceptance/zh_barge_lib.py`、`scripts/acceptance/zh-barge-{record,verify}.py`、`tests/python/test_zh_barge_corpus.py`、`package.json`（`eval:zh-barge:*` 4 入口） | docs/23 §zh-barge（Q2/Q9 冻结）：40 条分布 20/10/10，清单入库无音频，持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge/`，文件名 `<subset>-<NN>-<take>.wav`；实录时间窗待 P6.5 单独确认 | 清单 schema/语义/20-10-10 分布断言 + corpus sha256 复核 + `repo-no-tracked-audio` 全 PASS；`--smoke` 生成 40 条合成占位 WAV 与 takes 清单并验证断点续录（跳过已有、重录缺失），synthetic 清单无 `--allow-synthetic` 被校验器拒绝；未执行物理录音（E4 待 P6.5），不改 docs/22/23 | 本分支提交 |

### P6-V1 偏差与决策

1. **判决优先级逐字从 docs/22**：docs/22 §门控与状态机判决表明确「判决顺序 = `src/core/barge-in.ts` fail-closed 顺序」，未另定：`NOT_PLAYING > AEC_UNAVAILABLE > AEC_NOT_CONVERGED > REFERENCE_GAP > REVERSE_GENERATION_MISMATCH > NEAR_END_UNKNOWN > NO_NEAR_END > TOO_SHORT > OK`；`diis_aec_tests` 用全表驱动与多条件同时失败用例钉死顺序。
2. **数值域与 C++ 表示**：`reverse_generation`/`near_end_duration_ms` 以 `std::int64_t` 镜像 TS `number`，使越域负值可表示并由 `validateAecObservation`/`makeAecObservation` 拒绝（构造校验）；`decideBargeIn` 保持与冻结 TS 签名一致的纯函数语义，context 在边界由 `validateBargeInContext` 校验。
3. **FakeAecProvider 语义**：CI 测试替身、无 DSP；`process` 原样回传 capture 帧 + 注入 observation（无注入时返回 fail-closed 默认 `{UNAVAILABLE, UNKNOWN, false, 当前 reverse_generation, 0}`）；`reset(reason)` 内置 `reset_count+=1`/`reverse_generation+=1` 后运行可编程 handler，支持 TEST-BRG-006 旧代证据构造。
4. **DEC-P6-001 根因修复（不降断言）**：详见 `lifecycle/P6/04-DEVIATIONS-AND-DECISIONS.md`；P5 遗留竞态经基线复现（`replacement_of_a_finished_zero_audio_attempt_requeues_the_snapshot` 瞬时队列断言失败与 close/join 挂死），修复后 `diis_tts_tests` 48 例连跑 3 次 0 失败。
5. **证据/状态回填边界**：本切片按所有权只登记实现日志与 DEC-P6-001；TEST-BRG-004/005/006 的 `docs/11`/矩阵/`evidence/barge-in/` 与 docs/13 台账回填由收尾切片统一处理（E3 证据命令：`diis_aec_tests` 9 例 + `diis_tts_tests` 48 例，均无 E4 数字）。

### P6-V5 偏差与决策

1. **新 TU 命名**：沿用 `docs/22` 新增件清单的 `playback_drain_gate.{h,cpp}`（落 `native/audio-worker/core/`，编入 `diis_audio_core`，PipeWire-free 可测层）；`PlaybackSinkCore` 追加截流状态与账本列，默认路径（未调用 `request_cutoff()`/`trigger()`）与 P5 行为逐位一致。
2. **`discarded_unwritten` 记账口径**：已写出账本行只在设备写出瞬间产生，被截流弃置的帧不产生行，因此 `discarded_unwritten` 作为账本汇总列（核心计数器）而非行字段；恒等式按 `docs/22` 扩展为 `submitted = written (ledger rows) + discarded_stale_frames + discarded_unwritten`。sink 已 pop 但尚未写出的部分帧（pending）在截流时放弃并计入 `discarded_unwritten`，以保持恒等式精确。
3. **零填充分类**：截流排空期的零填充只计入独立 `drain_zero_frames`（10 ms 帧单位向上取整），不触碰既有 `record_underrun` 的 EOS/tail_zero 分类；`startup_zero`/`underrun`/`tail_zero` 语义与计数不变。
4. **截流开关与触发**：`PlaybackDrainGateConfig{enabled=true, device_quantum_samples=1024}`；`trigger()` 仅在 `PlaybackController::explicit_stop()` 已接受（`StopAccepted`）且开关打开时武装截流标志（原子），幂等保留首次 `accepted_ns`。`PipeWirePlaybackSink::trigger_cutoff()` 为唯一触发接缝，未调用即默认行为；在 process 回调（单一 ring 消费者）激活截流并排空，完成时记录 `drain_complete_ns` 并停流。
5. **E3 口径边界**：合成时钟断言仅验证模型侧「stop→零填充排空 ≤ 一个设备量子」，按 CODING_STANDARDS §8 不冒充 E4 物理静音测量；TEST-BRG-008 仍为目标机外部回采 E4 证据，本切片不改 `docs/11`/矩阵状态。
6. **P3 冻结件零改动**：`playback_controller.*`、`frame_ring.*`、`pipewire_device_backend.*` 在 `p6/v5` diff 中零变更；未改 `schemas/` 与 `tts_tests.cpp`。

### P6-V9 偏差与决策

1. **清单先行、实录后补**：本切片只落 40 条清单文本与采集元数据计划（`evidence/p6/corpus/zh-barge.json`，逐条 `duration_ms`/`sha256`/`capture` 为 `null`）；实录时间窗待 P6.5 按 Q2 单独确认后由 `zh-barge-record.py` 写入持久盘 takes 清单（含时长/sha256/采集元数据），不预造音频或数字。
2. **合成占位与实录分道**：`--smoke` 产物为 16 kHz 单声道确定性合成占位 WAV，清单标记 `manifest_kind=smoke-synthetic` 且每条 `synthetic=true`；校验器无 `--allow-synthetic` 时以 `takes-not-synthetic-as-recorded` 拒绝，避免占位冒充实录/E4 证据。
3. **持久盘与 /tmp 禁令**：真实录音默认根 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge/`，脚本拒绝 `/tmp`（含 `tempfile.gettempdir()`）作为真实录音根；`--smoke` 测试可在临时目录运行，仓库内只入清单/Schema/脚本/单测，`.gitignore` 既有 `*.wav`/`*.pcm` + 校验器 `repo-no-tracked-audio` 双保险。
4. **物理 HDA 外放条件**：真实模式预检 `pactl` 默认 sink 必须为 docs/04 的 HDA analog-stereo、目标 capture source 存在，采集元数据登记 sink/source、录音设备、摆位、距离（`--distance` 必填）与音量档；不触碰系统音频配置。
