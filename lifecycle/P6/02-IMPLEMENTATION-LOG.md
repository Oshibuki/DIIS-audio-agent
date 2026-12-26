# P6 AEC 与 Barge-in — Implementation Log

> 文档版本 0.3.2 ｜ 状态：In Progress ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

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
| 2026-12-26 | P6-V6 最小 `StopReceipt`、控制面与 Web 控制台（#75） | `native/audio-worker/core/playback_control.{h,cpp}`（新建）、`native/audio-worker/cli/playback_control_server.cpp`（新建）、`native/audio-worker/tests/playback_receipt_tests.cpp`（新建）、`native/audio-worker/CMakeLists.txt`、`src/playback/{types.ts,control-client.ts,web-console.ts,console.html,console-cli.ts,index.ts,README.md}`（新建）、`src/testing/mocks/mock-playback-control.ts`（新建）、`tests/contract/playback-control.test.ts`（新建）、`tests/unit/playback-console.test.ts`（新建）、`package.json`（新增 `console:web` / `test:contract:playback` 脚本） | stop 接受瞬间产生冻结三字段 `StopReceipt{playback_tx_id, accepted_ns, submitted_frontier}`（`submitted_frontier` 取设备写游标/账本末行 `end_sample`，幂等重发返回首次回执且 `accepted_ns` 单调）；新增 0600 UDS 控制面（查询状态快照 + `playback.explicit_stop` 回执/`playback.stop_accepted` 事件信封 + `playback.record_physical_silence` 独立事件）与 TS 客户端（Mock 路径契约）；物理静音作为独立事实记录 `observed_ns` 并引用 V5 截流/账本计数（`drain_complete_ns`/`discarded_unwritten`/`drain_zero_frames`/恒等式），不改写 `accepted_ns`；ADR-013 Web 控制台仅绑定 `127.0.0.1`、0600 token 鉴权，页面展示 AEC 健康度/near-end/门控原因/Stop 回执/物理静音独立卡片并在无 AEC/无播放时降级；冻结 schema 与 P3/P5 冻结件零改动 | ctest `diis_playback_receipt_tests` 4 例 + `tests/contract/playback-control.test.ts` 5 例 + `tests/unit/playback-console.test.ts` 4 例；真实 native 控制面 + 控制台 + 无头 Chrome 页面实测（AEC CONVERGED/NEAR_END/OK、stop 回执三字段、物理静音独立、无 AEC/无播放降级）；E3/demo 服务器不冒充 E4（TEST-BRG-007/008 仍 PLANNED 待 #77） | 本地 commit（见下方） |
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

### P6-V6 偏差与决策

1. **控制面落点**：仓库原先无 `AudioWorkerClient`，仅有 `src/audio/control-client.ts` 的一次性 hello 协商。按 docs/22 预留落点新建 `src/playback/`（客户端/控制台/类型），复用 ADR-008 长度前缀 JSON 帧与 hello 握手，新增独立高优先级 playback 控制面消息（`playback.status` / `playback.explicit_stop` / `playback.record_physical_silence`）；native 侧新增 `PlaybackControl`（`diis_audio_core`，PipeWire-free）与 `diis_playback_control_server`（0600 UDS）。
2. **Web 控制台落点**：docs/22 已列 `src/playback/` + 本地静态页，无需另建 `apps/`/`web/`；静态页为 `src/playback/console.html`（无外部脚本/样式，TS 侧无构建门），启动器 `console:web` 入口。启动/验证方式见 `src/playback/README.md`。
3. **`submitted_frontier` 口径**：按 docs/22 取 stop 接受瞬间设备写游标前沿（`PlaybackSinkCore::output_samples()`，等于账本最后一行 `end_sample`）；已在途但未写出的驻留帧不计入前沿并随后续 `discarded_unwritten` 如实记账。`accepted_ns` 与 `observed_ns`（物理静音）同一单调时钟但分别记录，绝不合成一个数；事件信封按冻结 `conversation-events.schema.json` 的 `playback.stop_accepted`/`playback.physical_silence` payload 发出。
4. **独立物理静音引用**：`PlaybackPhysicalSilence` 引用 V5 的 `drain_complete_ns`/`discarded_unwritten`/`drain_zero_frames` 与 `submitted_frames`/`written_frames`/`discarded_stale_frames` 并计算账本恒等式；native 服务仅在收到 `playback.record_physical_silence` 命令时记录观测事实，绝不由 stop 自动合成物理静音。独立 `diis_playback_control_server` 为 E3/demo 会话驱动（模拟帧经真实 P3/P5 组件写出），不声称 E4 物理静音；真实 audio-worker 组合由 P6 harness（#77）接入。
5. **停止触发来源**：控制面/Web API 固定记录 `non_voice_confirmation`（ADR-013 接口影响；CLI 仍为等价入口 `diis_playback_cli`/`playback.explicit_stop`）。幂等重发返回首次回执、保留首次 source 且不重复发事件。
6. **降级展示**：无 AEC（`health=UNAVAILABLE`）显示 `explicit_stop_only` 横幅；无播放（`playing=false`/`has_session=false`）显示无播放横幅并禁用停止按钮；物理静音未确认时显示「尚未确认（P6 仅由外部回采确认）」。
7. **零改动声明**：`schemas/diis-v0.3.schema.ts`（含 `StopReceipt` 签名）、P3 `PlaybackController`/`FrameRing`/`PipeWireDeviceBackend`、P5 既有类与 `native/services/tts-ltvox/tests/tts_tests.cpp` 在本切片 diff 中零变更；未改 docs/11/矩阵状态（TEST-BRG-007/008 由 #77 目标机 E4 证据回填）。

### P6-V9 偏差与决策

1. **清单先行、实录后补**：本切片只落 40 条清单文本与采集元数据计划（`evidence/p6/corpus/zh-barge.json`，逐条 `duration_ms`/`sha256`/`capture` 为 `null`）；实录时间窗待 P6.5 按 Q2 单独确认后由 `zh-barge-record.py` 写入持久盘 takes 清单（含时长/sha256/采集元数据），不预造音频或数字。
2. **合成占位与实录分道**：`--smoke` 产物为 16 kHz 单声道确定性合成占位 WAV，清单标记 `manifest_kind=smoke-synthetic` 且每条 `synthetic=true`；校验器无 `--allow-synthetic` 时以 `takes-not-synthetic-as-recorded` 拒绝，避免占位冒充实录/E4 证据。
3. **持久盘与 /tmp 禁令**：真实录音默认根 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge/`，脚本拒绝 `/tmp`（含 `tempfile.gettempdir()`）作为真实录音根；`--smoke` 测试可在临时目录运行，仓库内只入清单/Schema/脚本/单测，`.gitignore` 既有 `*.wav`/`*.pcm` + 校验器 `repo-no-tracked-audio` 双保险。
4. **物理 HDA 外放条件**：真实模式预检 `pactl` 默认 sink 必须为 docs/04 的 HDA analog-stereo、目标 capture source 存在，采集元数据登记 sink/source、录音设备、摆位、距离（`--distance` 必填）与音量档；不触碰系统音频配置。

## P6-V2（#71）：参考信号 tee、`reference_generation` 绑定与 Reference Gap 检测

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | P6-V2 #71 参考 tee / 代次作废 / 缺口检测 | `native/audio-worker/core/playback_driver.{h,cpp}`（仅追加可选写出观察者钩子）、新增 `core/aec_reference_tap.{h,cpp}`、`core/aec_reference_gap.{h,cpp}`、`tests/aec_reference_tests.cpp`、`native/audio-worker/CMakeLists.txt` | 工单 #71 全部 Acceptance | 设备写出瞬间可复制参考 PCM 并携带账本行元数据；缺口检测产出 `reference_gap`；P3 冻结件零改动 | 见 p6/v2 提交 |

### P6-V2 偏差与决策

1. **写出点钩子（不改 P3 冻结件）**：`PlaybackSinkCore` 追加可选 `WriteObserver`（`set_write_observer/clear_write_observer/has_write_observer`），在 `mark_written` 记账之后以只读 PCM 视图 + 账本行 `PlaybackLedgerEntry` 调用；未安装观察者时路径与 P5 完全一致（不回调、不复制）。观察者启用时 `next_output_frame` 额外保存一份完整帧快照，原因：`PipeWirePlaybackSink::fill_from_core` 在分片（quantum 1024 非 1920 整倍数）时会对 `pending` 做 memmove/缩短，`mark_written` 入参只剩偏移后的尾部，不能作为参考 PCM；关闭观察者即恢复零拷贝。`PlaybackController`/`FrameRing`/`PipeWireDeviceBackend` 零改动（`git diff --stat 8db430a -- ...` 为空）。
2. **Reference tee（`aec_reference_tap.*`）**：`AecReferenceTap` 实现写观察者；开关默认 **OFF**（`AecReferenceTapConfig.enabled=false`，attach 时不安装观察者 → 零拷贝零回调）；开启时在 `mark_written` 瞬间将 PCM 复制进预分配有界队列（默认 64 帧 = 640 ms，满则丢最旧并计 `overflow_frames`），并覆盖账本行元数据：`generation/sequence/start_sample/end_sample`（写游标）与 `written_ns`，与输出账本样本级对齐。`ReferenceFrame` 为自持有 PCM 副本，供 `AECProvider::pushReference`。
3. **`reference_generation` 与旧代作废**：`reference_generation()` 直接读 P5 `playback_generation` 原子（不新造代次）；`sync_generation()`（`pop()` 与下一次写出亦隐式同步）检测推进后记录 `last_invalidated_generation`、`generation_switches`，清除队列中旧代参考并计 `invalidated_frames`；切换后旧代 pop 的帧在写出时若代次已变则拒收计 `stale_writeout_frames`。消费方以参考帧 `header.generation` 填 `AecObservation.reverse_generation`，V1 门控据此走 `REVERSE_GENERATION_MISMATCH`（TEST-BRG-006）。
4. **Reference Gap 检测（`aec_reference_gap.*`）**：`ReferenceGapDetector` 以采集帧（10 ms）为采样时钟，`on_reference_written` 喂写出事件：
   - 阈值参数化于 `ReferenceGapConfig`：默认 `max_missing_frames=20`（20 帧/200 ms，docs/22 §参考信号链路规则 1）、`max_drift_ns=100 ms`（规则 3 对齐窗漂移）、`gap_on_capture_discontinuity=true`（规则 2）、`gap_after_reset=true`（规则 4）。默认值在头文件注释与本节文档化。
   - 写出断档：采集连续 >`max_missing_frames` 帧无写出行 → `reference_gap=true`；写出行恢复 → `on_reference_written` 立即清除 `reference_gap` 并重置缺帧计数（`gap_episodes` 记一次）。
   - 采集 discontinuity / 采集 generation 变化、AEC reset 后首个参考帧前 → gap；`set_playback_idle(true)` 在 EOS/启动零填充窗口暂停断档与漂移计数（不清除已有 gap）。
   - 偏差：规则 3 的对齐窗漂移按相对基线偏移变化解释（`max_drift_ns` 可配 0 关闭）；依据仅 docs/22 一句表述，若后续 AEC 适配器固化更精确口径再调整。
5. **与 P6-V5 合并**：`PlaybackSinkCore` 同时保留 V5 截流状态/方法与 V2 写出观察者钩子；截流导致的 Starved 分支清除 `have_popped_pcm_` 快照标记，确保分片快照状态不跨帧泄漏；两套测试（`diis_playback_cutoff_tests`/`diis_aec_reference_tests`）并存。
6. **测试（`diis_aec_reference_tests`，7 例，CI 无设备依赖）**：样本级对齐（逐字节 PCM + 写游标/`written_ns`/generation/sequence 与账本逐行一致）、分片 memmove 后仍交付完整 PCM、tee 关闭零复制且运行期可开关、代次推进/队列旧代作废/stale 写出拒收、合成帧流写出断档→gap 与恢复→false、默认 20 帧与参数化阈值、discontinuity/reset/drift/idle。
7. **验证**：`diis_aec_reference_tests` 7/7 PASS、`diis_playback_driver_tests` 11/11 PASS、合并后全套 native ctest（13/13 含 `diis_playback_cutoff_tests`）与 `npm run check` 全绿；P3 冻结件 diff 为空。

## P6-V3（#72）：WebRTC APM 路线 A 源码构建与进程内适配器

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | P6-V3 #72 AEC 路线 A：WebRTC APM 源码构建、构建开关/拒配与进程内适配器 | `scripts/acceptance/webrtc-audio-processing-build.sh`（新建）、`native/CMakeLists.txt`（`DIIS_BUILD_AEC` 默认 OFF）、`native/audio-worker/CMakeLists.txt`（pkg-config 接缝、ON 目标、拒配测试）、`native/audio-worker/aec_apm.cmake`（新建前缀强校验）、`native/audio-worker/core/aec_engine_apm.{h,cpp}`（新建适配器）、`native/audio-worker/tests/aec_apm_tests.cpp`（新建）、`native/audio-worker/tests/aec_apm_reject_test.cmake` + `tests/aec_apm_probe/CMakeLists.txt`（新建拒配测试）、`package.json`（`aec:build`/`aec:check`/`test:native:aec`）、`evidence/p6/EV-BRG-BUILD-001.md`（新建登记）、`docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md`（台账行） | 工单 #72 Acceptance：pin v1.3 源码构建到持久盘（BSD-3-Clause + abseil Apache-2.0 登记、免 sudo、无 `/tmp`）；`DIIS_BUILD_AEC` OFF 零依赖 / ON 缺产物坏路径拒配；AEC3+内建 VAD 适配器实现冻结 `AECProvider`（48k/2ch/480/1920B）；health/near_end 映射与合成回声冒烟（ERLE 下降、近端通过） | P3/P5 冻结件与 `schemas/diis-v0.3.schema.ts` 零改动；默认 OFF 的 CI/全量 native 无 WebRTC 依赖；TEST-BRG 状态不提前回填 | 见 p6/v3 提交 |

### P6-V3 偏差与决策

1. **上游 pin 与产物位置**：`libwebrtc-audio-processing` 固定 `v1.3`（commit `8e258a1933d405073c9e6465628a69ac7d2a1f13`，tarball sha256 `b0440488…`），与系统运行库 `libwebrtc-audio-processing-1.so.3`（包 1.3-3）同版；构建脚本把源码/工具/构建/安装全部放持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/deps/webrtc-audio-processing/{sources,tools,build,install}`，脚本拒绝 `/tmp` 与 `/var/tmp`。meson wrap 捆绑 abseil-cpp 20230125.1（源码 sha256 `81311c17…`、wrapdb 补丁 sha256 `112ee720…`，Apache-2.0）一并校验并登记。许可证文本（`COPYING`/`webrtc/LICENSE`/`abseil-cpp-LICENSE`）与 `BUILD-INFO.json` 随装到 prefix 的 `share/`，`EV-BRG-BUILD-001` 与 docs/13 台账登记；上游源码未 vendor 入库。
2. **pkg-config 名称与 absl 头路径**：上游 meson 安装 `webrtc-audio-processing-1.pc`，而 docs/22 指定 pkg-config 名 `libwebrtc-audio-processing-1`（Debian 包名）；构建脚本在安装后生成同内容的 `libwebrtc-audio-processing-1.pc` 别名，并在 `Cflags` 补 `-I${includedir}` 以覆盖装到 `install/include/absl` 的捆绑 abseil 头（上游 `.pc` 只含 `-I${includedir}/webrtc-audio-processing-1`）。CMake ON 块只查找 `libwebrtc-audio-processing-1`，并给测试可执行设置 `BUILD_RPATH` 指向持久盘 `libdir`，实测 `ldd` 不落系统库。
3. **构建开关与拒配（同 P5 先例）**：`DIIS_BUILD_AEC` 默认 OFF；OFF 下仅注册无 WebRTC 依赖的 `diis_aec_apm_reject_tests`（一次性 fixture）。ON 时 `aec_apm.cmake::diis_validate_webrtc_aec_prefix` 校验 prefix 存在/非 `/tmp`、manifest 版本与源码 SHA、BSD-3-Clause 许可证文本、头/库/`.pc`、安装库 sha256、`pkg-config --modversion libwebrtc-audio-processing-1 == 1.3`，任一失败 `FATAL_ERROR` 拒配；reject 测试 11 例（10 拒配 + 1 阳性对照）。适配器 `ApmAecProvider::create` 对非法阈值/窗口配置返回 `nullptr` + error 取代“启动拒配”；APM 内部创建/初始化失败不崩溃/不降级，按冻结健康映射报 `UNAVAILABLE`（`available()==false`）。Q1 允许的 `sudo apt install ...-dev` 后备未使用、不自批。
4. **健康收敛判据与阈值口径**：APM `echo_return_loss_enhancement` 在默认 AEC3 配置下上限约 6.2 dB（`EchoCanceller3Config::erle.max_l=4`），故收敛门默认 `min_converged_frames=50` 且 `min_erle_db=3.0`（可配）；退化含 docs/05 的 10 s 收敛超时（`convergence_timeout_frames=1000`）与 APM `divergent_filter_fraction` / `residual_echo_likelihood_recent_max` 超阈值（锁存至 reset）。近端能量双阈值默认 `-40/-50 dBFS`（10 dB 滞回）与参考活跃阈值 `-45 dBFS`、保持 3 帧为**临时默认**，待 POC 标定后按 `DEC-P6` 冻结；全部在 `ApmAecConfig` 暴露，不在适配器体内硬编码。
5. **`reverse_generation` 与 reset 作废语义**：适配器从参考帧 `header.generation` 取最大值作为证据代次（复用 P5 `playback_generation`，不新造代次）；`reset(reason)` 重初始化 APM 并令 `reverse_generation += 1`，旧代参考帧被拒收计 `stale_reference_frames`，reset 前证据经冻结 `decideBargeIn(ctx.reference_generation=新值)` 得 `REVERSE_GENERATION_MISMATCH`；新代参考帧来到时推进代次并使上一代参考帧 stale。`reference_gap` 在适配器恒 `false`，由 V2 `ReferenceGapDetector`/组合层（P6 后续切片）拼接。
6. **near_end 四值与 E3/E4 边界**：融合严格按 docs/22：VAD 与能量一致才 `NEAR_END`，一致静默时按参考近期活跃分 `ECHO_ONLY`/`SILENCE`，不一致报 `UNKNOWN`（保守）；`near_end_duration_ms` 连续 `NEAR_END` 每 10 ms 帧累加，其余归零。合成回声冒烟仅 E3 行为断言（纯回声 cleaned 输出较输入下降 ≥10 dB 门限、实测约 30 dB；近端 300/700 Hz 通过且 `NEAR_END` 连续 ≥150 ms），不产 E4 物理数字、不宣称 `TEST-BRG-001..010` PASS，`docs/11`/矩阵状态未改。
7. **验证**：`scripts/acceptance/webrtc-audio-processing-build.sh --check` OK；ON configure + `ctest --test-dir build/native-aec` 15/15 PASS（含 `diis_aec_apm_reject_tests` 与 `diis_aec_apm_tests` 6 例 0 失败）；ON 坏路径（`/tmp`、不存在）configure exit 1；默认 OFF `npm run test:native:model-services` 17/17 PASS（零 WebRTC 依赖）；`npm run check` 全绿（见收尾验证）。P3 冻结件（`playback_controller.*`/`frame_ring.*`/`pipewire_device_backend.*`）与 `schemas/diis-v0.3.schema.ts` 零变更。
