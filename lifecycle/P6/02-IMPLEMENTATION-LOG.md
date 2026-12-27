# P6 AEC 与 Barge-in — Implementation Log

> 文档版本 0.3.4 ｜ 状态：In Progress ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [记录](#记录) · [P6-V8](#p6-v8-77barge-in-端到端-harness-cli外部回采与目标机-e4-阻塞)

## P6-V8（#77）barge-in 端到端 harness CLI、外部回采与目标机 E4 阻塞

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-27 | **P6-V8（#77）**：barge-in harness CLI、外部回采静音检测、E4 驱动/分析脚本、CLI 显式停止入口与目标机 E4 阻塞收口 | `native/audio-worker/core/loopback_silence_monitor.{h,cpp}`（新建）、`native/audio-worker/cli/barge_in_harness.cpp`（新建）、`native/audio-worker/core/pipewire_playback_sink.{h,cpp}`（仅追加可选 `max_buffer_bytes`，默认 0 保持 P5）、`native/audio-worker/tests/loopback_monitor_tests.cpp`（新建）、`native/audio-worker/CMakeLists.txt`、`src/playback/stop-cli.ts`（新建）、`src/playback/README.md`、`scripts/acceptance/brg-e4-driver.ts`/`brg-e4.py`/`brg_e4_lib.py`/`brg-e4.sh`（新建）、`tests/python/test_brg_e4_stats.py`、`tests/unit/stop-cli.test.ts`（新建）、`evidence/p6/{EV-BRG-HARNESS-001,EV-BRG-003,EV-BRG-007,EV-BRG-008,README}.md`、`evidence/p6/brg-e4-freeze.json`、`evidence/p6/raw/brg-e4/`、`docs/11`、`docs/13`、`tests/acceptance-test-matrix.md`、`lifecycle/P6/{02,03,04}`、`package.json` | 工单 #77 Acceptance：harness 真实服务/sink/截流/StopReceipt 控制面/可选真 AEC + 外部回采 + 账本导出；脚本采集 + Profile V 清理纪律；目标机 003/007/008 | E3 全绿；目标机 E4 因外部下调默认 Sink 音量至 0.01 导致外部回采探测与底噪不可分，按主 agent 裁决登记 BLOCKED（两次尝试作废不记分），待 V10 #79 负责人时间窗按冻结口径重跑；P3 冻结件/schema 零改动 | 见 p6/v8 提交 |

### P6-V8 偏差与决策

1. **DEC-P6-005（外部回采仪器与阈值冻结，修订 2）**：外部回采=运行时查询 HDA 采集源（物理麦克风边界）；度量=每 10 ms 帧 Hann 窗 Goertzel 在 4 kHz 播放探测频率的电平 dBFS（宽带 RMS 同步记录不作判定量，本机 7%/3% 音量下宽带环境底噪约 −42 dBFS 不可分）；阈值 −54.0 dBFS、保持 5 帧（50 ms）、确认帧为保守点同时记 onset；tone-present −52.0 dBFS；007 50 ms / 008 250 ms 按 docs/23 Q10 冻结未放宽；`recorded_at=2026-12-27T00:12:48+08:00` 先于任何有效正式数据；原 2 kHz 标定（DEC-P6-002 编号已被 V4 占用，合并后顺延）因外部音量 0.07→0.03→0.01 变化与首版缓冲抖动修订替代，作废不记分。
2. **DEC-P6-006（TEST-BRG-003 声学插话夹具）**：每会话 20 次近端激励为脚本 3 kHz、250 ms、幅度 0.9 脉冲经同一物理默认 Sink 播放，由 HDA 外部回采 3 kHz 探测 ≥−56 dBFS（≥3 帧）确证到达麦端；门控观测须全部 `AEC_UNAVAILABLE`/`interrupt=false`/`auto_stops=0`；非 zh-barge 真人口述（真人语料与 002 归 V10/P6.5）。
3. **DEC-P6-007（fast-drain 预排队上限）**：P5 `pipewire_playback_sink` 默认 pw_buffer max=49152 B 会在 stop 前预排队约 250 ms，实测物理静音 ~272 ms 超 250 ms 线；新增可选 `PipeWirePlaybackSinkConfig.max_buffer_bytes`（默认 0 保持 P5 行为），harness 设 4096 B（一个 1024 样本量子）且每 buffer 填满量子（首版仅按 `requested` 256 B 小提示填充导致可听播放抖动，已被本实现替代；独立 monitor 录波确认稳定）；校准 probe 静音 confirmed 146–164 ms（不计分）。P3 冻结件/schema 零改动。
4. **目标机 E4 阻塞**：默认物理 Sink 用户音量被外部逐步下调（0.07→0.03→0.01，DIIS 只读未改写）；0.01 时 4 kHz 探测中位 −60.65 dBFS 与底噪 −61.4 dBFS 不可分；主 agent 裁决不调高音量、003/007/008 登记 BLOCKED，待 V10（#79）时间窗重跑；两次尝试（00:06/00:13）作废不记分。
5. **验证**：E3 单测/分析/CLI 与 native ctest 见 `EV-BRG-HARNESS-001` 与收尾 `npm run check`；合并 `p6/aec-bargein`（V4）后复跑核心测试与文档校验。

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-27 |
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

## P6-V4（#73）：AEC 路线 B POC 适配器与双路线同素材六维对照

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | P6-V4 #73 AEC 路线 B `module-echo-cancel` POC 适配器、运行期加载/卸载快照脚本、双路线同素材 POC 与 OQ-07 终裁 | `native/audio-worker/core/aec_engine_pw_probe.{h,cpp}`、`native/audio-worker/tests/aec_pw_probe_tests.cpp`、`native/audio-worker/cli/aec_poc_probe.cpp`、`native/audio-worker/CMakeLists.txt`、`scripts/acceptance/aec-poc-pw.sh`、`scripts/acceptance/aec_poc_signal.py`、`scripts/acceptance/aec_poc_snapshot.py`、`scripts/acceptance/aec_poc_proc.py`、`scripts/acceptance/aec_poc_prepare.py`、`scripts/acceptance/aec_poc_analyze.py`、`evidence/p6/EV-BRG-POC-001.md` + `EV-BRG-POC-001-data.json` + `EV-BRG-POC-001-erle.csv` + `EV-BRG-POC-001-10min-smoke.json`、`adr/ADR-021-AEC-ENGINE-ROUTE.md`、`docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md`、`lifecycle/P6/04-DEVIATIONS-AND-DECISIONS.md` | 工单 #73 全部 Acceptance；OQ-07 双路线 POC 数据裁决 | 路线 B 适配器 E3 10 例；POC 运行期加载/卸载 8 项快照 diff 全 PASS；20 s 双路线同素材六维数据 + 10 min 纯回声 smoke；`DEC-P6-002/003/004`；ADR-021 Accepted（选路线 A，路线 B 落选保留 POC-only）；OQ-07 进展更新保持 Open 至门禁签字。P3/P5 冻结件与冻结 schema 零变更 | 见 p6/v4 提交 |

### P6-V4 偏差与决策

1. **路线 B 适配器分层与构建门**：`aec_engine_pw_probe.{h,cpp}` 编入 `diis_audio_core`（仅 libc 子进程调用 `pactl`，不链接 PipeWire 客户端库），因此默认 `DIIS_BUILD_AEC=OFF` 的 CI 也编译并运行 `diis_aec_pw_probe_tests`（10 例，Fake `PwEchoCancelControl`，无设备/无 PipeWire 依赖）；真实模块生命周期与流路由由目标机脚本 `aec-poc-pw.sh` + `pactl` + `pw-link` 驱动。P3/P5 冻结件与 `schemas/diis-v0.3.schema.ts` 零改动；`PwProbeAecProvider` 实现冻结 `AECProvider`（`id()`=`pw-echo-cancel-probe`、`pushReference`/`process`/`reset`），额外 `load()`/`unload()` 生命周期不在冻结接口内。
2. **`health` 估计口径与 `(estimated)` 强制标注**：模块在 PipeWire 图内消回声且不暴露收敛/残差/VAD 状态；适配器 `health` 由 cleaned 流残差能量在参考活跃帧上的保守估计给出（`UNAVAILABLE` 为直接加载失败事实；`ADAPTING/CONVERGED/DEGRADED` 为估计），`health_is_estimated()` 对估计态返回 true（UNAVAILABLE 返回 false），`health_label()` 对估计态强制拼 `(estimated)`，`health_basis()` 明示无引擎状态；`near_end` 能量单源并在估计窗内报 `UNKNOWN`，`near_end_source()` 明示无 VAD。强近端/残差不可区分处按参考活跃帧计 residual（保守，不把回声误当近端）。
3. **运行期加载实现偏差（`DEC-P6-004`）**：使用 `pactl load-module module-echo-cancel ...`（映射同一个 `libpipewire-module-echo-cancel.so`，返回数字 module id 供 `pactl unload-module`），而非一次性 `pw-cli load-module`（其模块属客户端本地上下文，pw-cli 退出即销毁）。脚本拒绝 `/tmp`/仓库路径输出音频，全部音频只落持久盘；前后快照断言默认 Sink/Source 还原、模块/图节点零残留（`nodes_restored` 校验既有节点保留且无新增 `Audio/Sink|Audio/Source` 或残差前缀节点；长时轮中出现的无关用户应用 `Stream/Output/Audio` 节点不计为测试残留）、867 个音频配置文件内容/大小/mtime 零变更。
4. **POC 测量口径与标定（`DEC-P6-002`）**：双路线同素材（确定性合成 20 s 语音样参考 + −52 dBFS 环境噪声 + 近端对齐 pilot；非 zh-barge 实录）、同 transient null-sink 回环采集链路、同外部脚本 100 ms 滑窗 ERLE；路线 A 回放参考保留 20 ms 名义声学延迟（纯 null-sink 回环约 2 ms 低于 AEC3 稳定延迟范围，属受控 POC 口径而非物理声学路径）；路线 B raw/cleaned 用 pilot 1 样本级对齐、pilot 2 验证漂移（20 s 轮 0 样本，10 min 轮见记录）。参数在 10 min 短轮前冻结：能量 −40/−50 dBFS、参考活跃 −45 dBFS/3 帧、`min_near_end_ms=150`；路线 A min_converged_frames=50/min_erle_db=3.0/timeout=1000；路线 B 估计窗 500 帧（依据 20 s 轮外部 ERLE 稳定点 5550 ms 标定）、timeout=1000、残差收敛 −45 dBFS、退化 −35 dBFS/100 帧窗口、min_reference_active=20 帧。
5. **POC 实测与 OQ-07 终裁（`DEC-P6-003`）**：20 s 同素材六维数据（详见 `EV-BRG-POC-001`）：外部 ERLE 中位 A 36.33 dB（p10 28.01）vs B 80.10 dB（p10 71.68）；纯远端单讲门控误打断 0/2030 两路线；适配器收敛 A 2300 ms（外部 ERLE 稳定 1250 ms）vs B 估计 4990 ms（外部 ERLE 稳定 5550 ms）；CPU A 适配器 1.040% 单核等效（98.9 µs/帧）vs B 模块在 pipewire-pulse 6.90%（系统合计 delta +5.84%）；PSS A +2731 KB vs B 系统侧 +33624 KB；可观测性 A 引擎内部状态 + VAD/能量双源 vs B 仅估计 `(estimated)` + 能量单源。有效 60 s 连续三轮 smoke 误打断 0/7530、pilot 漂移 0、外部 ERLE 中位 A 36.42 dB/B 79.70 dB（10 min 尝试受共享桌面采集断点影响不采用，正式 001 仍 NOT RUN）。据此选路线 A（进程内 WebRTC APM）为验收链路 AEC 引擎，路线 B 落选保留 POC-only 对照适配器；ADR-021 更新 Accepted；docs/13 OQ-07 只更新进展段并保持 Open，待门禁签字后由 #80 关闭。
6. **连续参考时间线修正**：长时轮初跑发现 `for … cat ref.pcm` 逐次重启管道会在文件边界产生欠载间隙，导致录制的 raw 时间线相对无缝 tiled 参考偏移；脚本改为循环前拼成单个 `ref_play.pcm` 再由单次 `cat` 播放（20 s/60 s 轮复核 `drift_samples_vs_pilot1=0`），修正后重跑 10 min 短轮；初跑数据不采用，仅作脚本缺陷记录。

### P6-V4 验证

- `npm run lint && npm run lint:python && npm run typecheck`：PASS（含新增 Python POC 脚本 ruff 检查）。
- `npm run test:native:model-services`：**18/18 PASS**（合入前）；合入 p6/aec-bargein（#76）后 **19/19 PASS**（默认 `DIIS_BUILD_AEC=OFF`、零 WebRTC 依赖；含新增 `diis_aec_pw_probe_tests` 10 例与 `diis_barge_in_tests`）。
- `npm run test:native:aec`：**16/16 PASS**（合入前）；合入后 **17/17 PASS**（`DIIS_BUILD_AEC=ON`；含 `diis_aec_apm_tests` 6 例、`diis_aec_pw_probe_tests` 10 例、`diis_barge_in_tests`、`diis_aec_apm_reject_tests` 11 例；构建目标 `diis_aec_poc_probe`）。
- `scripts/acceptance/aec-poc-pw.sh --smoke`：8/8 快照 diff 断言 PASS（默认路由还原、模块/节点一致、零残留、867 配置文件零写入）。
- `scripts/acceptance/aec-poc-pw.sh --out-dir … --ref-seconds 20 --loops 1`：8/8 快照断言 PASS；20 s 双路线同素材六维数据落 `evidence/p6/EV-BRG-POC-001-data.json` + `EV-BRG-POC-001-erle.csv`（非 TEST ID）。
- `scripts/acceptance/aec-poc-pw.sh --out-dir … --ref-seconds 20 --loops 3`：8/8 快照断言 PASS；60 s 连续三轮 smoke（`pilot2.drift=0`，门控误打断 0/7530）。
- 10 min 尝试（`--loops 30`）：首轮暴露 loop 边界欠载（脚本已改为单 `ref_play.pcm`），次轮共享桌面下约 465–469 s 录制侧断点（lag −256/−768 样本、pilot2 drift 1536 样本），数据不采用、留持久盘未入库；已在 `EV-BRG-POC-001` 与 `DEC-P6-004` 如实登记，正式 001 仍 NOT RUN。
- `npm run check`：exit 0；lint / lint:python / typecheck / test:unit / test:python / `scripts/validate.py`（`TOTAL_FAIL 0`，含 evidence ledger/links/header 校验）全绿。
- 冻结面：`git diff --stat -- schemas/ native/audio-worker/core/playback_controller.* native/audio-worker/core/pipewire_device_backend.* native/common/frame_ring/frame_ring.*` 为空；仓库无音频文件入库。

## P6-V7（#76）：采集侧 near-end 检测、Barge-in 状态机与 AecObservation 生产

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | P6-V7 #76 状态机集成、采集侧 near-end 与 `AecObservation` 生产 | `native/audio-worker/core/aec_near_end.{h,cpp}`（新建）、`core/barge_in_state_machine.{h,cpp}`（新建）、`core/barge_in_engine.{h,cpp}`（新建）、`tests/barge_in_engine_tests.cpp`（新建）、`native/audio-worker/CMakeLists.txt`（`diis_audio_core` 追加 3 个源文件 + 新测试目标 `diis_barge_in_tests`） | 工单 #76 全部 Acceptance | 引擎无关组合层落地：采集侧能量 near-end + 双源融合；docs/05 Barge-in 五态状态机与转换事件；`AecObservation` 五字段全量生产（`reverse_generation` 与当前参考代次匹配）；`decideBargeIn` 接线；Fake AEC E3 端到端；P3/P5 冻结件零改动 | 见 p6/v7 提交 |

### P6-V7 偏差与决策

1. **状态机严格取 docs/05 + docs/22 迁移边**：`barge_in_state_machine.*` 只允许 `DISARMED→ARMED`（`playback_started&aec_converged`，引擎层加「参考就绪 + 无 gap」对应工单「播放开始+参考就绪」）、`ARMED→CANDIDATE`（`near_end`）、`CANDIDATE→ARMED`（`evidence_lost`）、`CANDIDATE→STOPPING`（`gate_ok`）、`STOPPING→SILENT`（`physical_silence`）、`ARMED→DISARMED`（`aec_not_converged`）、`SILENT→DISARMED`（`playback_started`）；`DISARMED→STOPPING`/`ARMED→STOPPING` 自动迁移被拒绝并计 `rejected_attempts`；显式 stop accepted 从任意非 SILENT 态直达 SILENT（docs/05「显式非法转换」行：stop accepted 直接视为 SILENT）。参考缺口命中时 ARMED 保持不迁移（不进入 CANDIDATE/STOPPING）；AEC `UNAVAILABLE`/`DEGRADED` 下不进入 ARMED，已 ARMED 按 docs/05 边回 DISARMED（docs/22「ARMED 的进入/保持以 aec_converged 为前提」）。CANDIDATE 1 s / STOPPING 2 s 超时告警每态访问一次，随 `snapshot().candidate_timeout_warnings` 可观测；每次转换记录 `{from,to,event,at_ns}`（`transitions()`/`drainTransitions()` + 每帧 `state_before/state_after`）。
2. **采集侧 near-end 双源接口**：`aec_near_end.*` 提供 cleaned 流 10 ms RMS 双阈值滞回能量检测（默认 −40/−50 dBFS，与路线 A 适配器临时默认一致，待 POC 标定冻结）与保守融合 `fuseNearEnd(provider_near_end, energy_active)`：provider `UNKNOWN` 永不提升；两源不一致判 `UNKNOWN`；一致时保留 provider 的 `NEAR_END`/`ECHO_ONLY`/`SILENCE`。另提供路线 B 单源辅助 `energyOnlyNearEnd(energy_active, reference_active, estimation_window_open)`（估计窗关闭时如实 `UNKNOWN`）。对路线 A（APM 已融合 VAD+能量）该层融合幂等安全；对 Fake/路线 B 提供真实能量交叉校验。
3. **`AecObservation` 五字段生产归属**（p6/fixa 修订，见下方评审修复记录）：`barge_in_engine.*` 每采集帧产出完整五字段——`health` 取 provider；`near_end` 取上述融合；`reference_gap` = V2 缺口检测器结果 **或**「当前参考代次无参考帧就绪」或「gap 恢复 reset 待执行/限速抑制」；`reverse_generation` = **provider 产出证据自带的代次**（`processed.observation.reverse_generation`，不再被引擎当前代次覆盖；引擎 `reference_generation_`（构造时取 `AecReferenceTap::reference_generation()`，随播放代次推进与参考帧代次前进，`resetAec` 后 `max(当前, playback_generation)+1`）只作 `ctx.reference_generation`）；`near_end_duration_ms` 由引擎按融合后连续 `NEAR_END` 帧 × 10 ms 计算（不采信 provider 自带时长，保证与最终 `near_end` 自洽）。正常稳态下 provider 证据代次与 `engine.referenceGeneration()` 一致；provider 返回旧代次证据时经冻结门控得 `REVERSE_GENERATION_MISMATCH`（不打断），参考未就绪期得 `REFERENCE_GAP`。
4. **参考链路接入**：每帧先 `tap.sync_generation()` + 排空 tee（`pushReference` + `gap.on_reference_written`，复用预分配 `reference_scratch_` 避免每帧分配），再以 `capture.header.generation` 作为采样时钟 `gap.on_capture`，再 `provider.process(capture)`。缺口检测参数与 V2 `ReferenceGapConfig` 一致（默认 >20 帧/200 ms、漂移 100 ms、不连续、reset 后首参考帧）；引擎空闲窗经 `setPlaybackIdle` 透传。
5. **门控接线与自动打断执行**：每帧调用 `decideBargeIn(obs, {playing, reference_generation, min_duration_ms})`（默认 150 ms，docs/04）。`OK` 时先保证 `ARMED→CANDIDATE→STOPPING` 不跳边，再置 `playing=false` 并仅调用一次 `StopAction` 回调；引擎不持有 `PlaybackController`/`PlaybackControl`，由组合层把回调接到 `PlaybackControl::accept_stop` + `PlaybackDrainGate::trigger`，物理静音由 `onPhysicalSilence` 独立驱动 `STOPPING→SILENT`（不把 stop accepted 当物理静音，延续 V5/V6 语义）。`TooShort` 进/留 CANDIDATE；`NO_NEAR_END`/`NEAR_END_UNKNOWN`/`REFERENCE_GAP`/`REVERSE_GENERATION_MISMATCH`/`AEC_NOT_CONVERGED` 走 `onEvidenceLost` 回 ARMED；`AEC_UNAVAILABLE`/`NOT_PLAYING` 不自动打断。重复/显式 stop 幂等：`onExplicitStopAccepted` 仅首次非 SILENT 转换计数与迁移。
6. **E3 口径与测试（`diis_barge_in_tests`，15 例 = V7 13 例 + p6/fixa 2 例，CI 无设备依赖）**：能量阈值/RMS 字面值、双源融合表、状态机全部合法边 + 非法 `DISARMED→STOPPING` 拒绝 + 转换事件断言、CANDIDATE 1 s/STOPPING 2 s 超时、五字段生产与各融合路径、Fake AEC 收敛 + 持续 NEAR_END 140 ms 不打断 / 150 ms 自动打断（经真实 P5/P2/V5/V6 组合：staging/controller/submitter/sink core/tap/control/drain gate → STOPPING → 排空物理静音 → SILENT，StopReceipt 前沿与账本恒等式成立）、`UNAVAILABLE` 全程不自动打断且显式 stop 有效、参考缺口期（断流 ≥200 ms，`stay ARMED`）在 NEAR_END 达时长时仍 `REFERENCE_GAP` 抑制且恢复经 `resetAec("reference_gap_recovery")`（provider.reset + 代次递增 + ≤3 次/分钟限速）后由新代证据再自动打断、ARMED→DISARMED（AEC 退化）、`reverse_generation` 匹配 + `resetAec` 使旧证据 mismatch + 新代重武装、CANDIDATE/STOPPING 中显式 stop、SILENT 后新播放重新武装；p6/fixa 新增「provider 返回旧代次 → `REVERSE_GENERATION_MISMATCH` 不打断」与「gap 恢复 reset 限速 3 次/分钟，超速不重置并保持抑制」两例。全部为 E3 行为断言，不产出任何 E4 延迟/误触发数字，不改 `docs/11`/矩阵状态（TEST-BRG-004/005/006 仍待收尾切片按证据回填，沿 V1/V5/V6 先例）。
7. **零改动与验证**：`PlaybackController`/`FrameRing`/`PipeWireDeviceBackend`（P3 冻结件）、`schemas/diis-v0.3.schema.ts`、`tts_tests.cpp` 零变更；`native/audio-worker/CMakeLists.txt` 仅追加 `diis_audio_core` 源与新测试目标。验证：`diis_barge_in_tests` 13/13 PASS；`npm run test:native:model-services` 18/18 ctest PASS（含 `diis_barge_in_tests`，零 WebRTC/PipeWire 依赖）；`npm run check` 全绿（lint/lint:python/typecheck/test:unit/test:python/validate:docs，`TOTAL_FAIL 0`）。

## P6-V10（#79）：zh-barge 实录与 001/002/009/010 设备 E4（Phase A：非设备交付）

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-27 | **P6-V10（#79）Phase A**：001/002/009/010 E4 驱动与统计判定、阈值/样本量冻结（DEC-P6-008/009）、E3 合成数据单测、证据骨架与负责人实录/Phase B runbook | `scripts/acceptance/brg-e4-driver.ts`（扩展 001/002/009/010 + 语料 take 校验/外部回采标注/长时循环）、`scripts/acceptance/brg_e4_lib.py`（`evaluate_001/002/009/010` + 流式账本/观测审计 + 语音 trial 声学起点/检测判定）、`scripts/acceptance/brg-e4.py`/`brg-e4.sh`（新 case、corpus/takes/spl 参数、汇总命名）、`evidence/p6/brg-e4-freeze.json`（`v10` 冻结块，recorded_at=2026-12-27T00:26:02+08:00）、`tests/python/test_brg_e4_v10_stats.py`（21 例合成数据 E3）、`evidence/p6/EV-BRG-001/002/009/010.md`（骨架无数字）、`evidence/p6/corpus/README.md`（负责人实录指引与 Phase B 命令）、`lifecycle/P6/{02,03,04}`、`docs/11`/`tests/acceptance-test-matrix.md`/`docs/13`/`docs/00`/`evidence/p6/README.md`、`package.json`（`eval:brg:*` 入口） | 工单 #79 Phase A 全部交付（设备测量与实录归 Phase B 负责人时间窗） | 001/002/009/010 驱动/判定/冻结可执行；E3 覆盖 PASS/FAIL/不完整分支；矩阵/docs11 保持 PLANNED 不提前 PASS；无设备测量、无音频入库、不碰冻结件/schema | 见 p6/v10 提交 |

### P6-V10 Phase A 偏差与决策

1. **DEC-P6-008（阈值与样本量数据前冻结）**：`evidence/p6/brg-e4-freeze.json` 新增 `v10` 块，`recorded_at=2026-12-27T00:26:02+08:00`（早于任何 001/002/009/010 正式数据；Phase A 无设备测量）。001 ≤1 次/10 min（3×10 min 三轮独立账本/观测）；002 漏检 ≤10% 且 p95 ≤300 ms（50 次，zh-barge-true 20 take01 + 同批补足 take02 20 + take03 10，≥5 s 间隔）；009/010 统计报告项只冻结报告格式 + 样本量（≥2 h + 20 条干扰循环、30 min 分段；3 音量×2 距离×10 句=60 格），无 PASS 阈值。
2. **DEC-P6-009（测量口径细化）**：001 播放素材登记为 harness 连续 4 kHz 确定性音（物理 Sink/参考 tee/AEC apm 真实链路；单源 TTS 接入归 P8）；自动打断时同轮内以新进程重启段续计至 600 s（段内独立账本/观测、轮间不结转），有效播放 ≥600 s 且打断 ≤1 才 PASS；002/010 以外部回采 10 ms 宽带 RMS 相对起声前 1 s 基线 p50 ≥+3.0 dB 判声学起点/刺激到达（未观测或起声前未 ARMED+CONVERGED 记测量无效，整体 FAIL，不冒充漏检）；002 检出 = 首个 `state_after=CANDIDATE`，整句结束+350 ms 尾窗未进 CANDIDATE 记漏检；010 6 条件 take 由 `zh-barge-record.py` 同批实录并登记 6 条件声级计 dB SPL（`--spl-json`，缺失判报告不完整）；009 干扰 20 条 take01 间隔 2 s 循环、自动打断续段至 ≥7200 s。
3. **Phase A 边界**：不录音频、不跑任何出声测量、不调音量、不写持久音频配置、不造数；`zh-barge-record.py` 由项目负责人按 `evidence/p6/corpus/README.md` 操作指引本人执行（130 takes ≈30–40 分钟 + 音量档 ~5–7% 可测 + 声级计登记）；设备时间窗 Phase B 由 orchestrator 另行派工。
4. **文件所有权与冻结面**：不碰 `schemas/diis-v0.3.schema.ts`、P3/P5 冻结件、zh-barge checklist/takes schema；不改 `docs/11` 判据文字与矩阵状态 token（001/002/009/010 保持 PLANNED，003/007/008 保持 BLOCKED），仅回填证据骨架 ID 与说明；证据骨架不含任何数字；无音频入库。
5. **验证**：`npm run check` 全绿（lint/lint:python/typecheck/test:unit/test:python/validate:docs；新增 `tests/python/test_brg_e4_v10_stats.py` 21 例合成数据 E3 通过，`scripts/validate.py` TOTAL_FAIL 0）；设备侧 001/002/009/010 未运行（Phase A 边界）。

## P6 评审修复（p6/fixa）：引擎正确性与记录一致性（F1/F2/F8/F9/F10/F11/S-2/S-4/S-7）

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-27 | P6 两轴评审 A 组逐项修复：F1 证据代次、S-2 参考缺口恢复 reset 与限速、F8/F9/F2/F10/F11/S-4/S-7 记录一致性 | `native/audio-worker/core/barge_in_engine.{h,cpp}`、`native/audio-worker/tests/barge_in_engine_tests.cpp`、`native/audio-worker/core/loopback_silence_monitor.{h,cpp}`、`docs/22-AEC-PROTECTED-BARGE-IN-DESIGN.md`、`adr/ADR-INDEX.md`、`docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md`、`evidence/p6/{EV-BRG-POC-001.md,README.md}`、`evidence/p6/raw/brg-e4/calibration/probe4k-20261227-001234-summary.json`、`lifecycle/P6/{02,04}` | review-standards F1/F2/F8/F9/F10/F11 + review-spec S-2/S-4/S-6(预留)/S-7 | 见本节「p6/fixa 偏差与决策」 | 见 p6/fixa 提交 |

### p6/fixa 偏差与决策

1. **F1（`barge_in_engine.cpp`）**：`processCapture` 的 `observation.reverse_generation` 取 `processed.observation.reverse_generation`（provider 证据代次），`reference_generation_` 仅作 `ctx.reference_generation`；新增行为测试 `e2e_provider_stale_reverse_generation_is_refused_as_mismatch`（provider 返回旧代次 0 → `interrupt=false`、`reason=REVERSE_GENERATION_MISMATCH`、不自动打断；证据刷新到当前代次后恢复 OK），使 §8 判据可证伪；保留 FakeAecProvider/APM 适配器自身 reset 代次递增语义与 S-2 联动。
2. **S-2（`barge_in_engine.{h,cpp}` + `docs/22`）**：参考缺口（gap 检测器 true→false）恢复路径调用 `resetAec("reference_gap_recovery")`（`provider.reset` + `reference_generation+1` + AEC 机 `ADAPTING`），reset 限速 ≤3 次/分钟；超速不重置 provider/代次并以 `reference_gap=true` 保持抑制，窗口允许后补 reset；reset 后的规则 4 gap 清除不再触发二次 reset。现有恢复测试改为「先 reset/代次递增，再以新代（gen 2）参考与证据恢复并自动打断」，新增 `e2e_reference_gap_recovery_reset_rate_limited`（3 次成功 reset + 第 4 次限速抑制 + 61 s 后补 reset）。`docs/22` 明确：gap 期间 `observation.health` 取 provider 实报（保持 `CONVERGED`），判决顺序走 `REFERENCE_GAP` 行，AEC 机状态 ≠ `observation.health`（若改 health 为 DEGRADED 会使 `TEST-BRG-004` 期望的 `REFERENCE_GAP` 变成 `AEC_NOT_CONVERGED`）。
3. **F8（`loopback_silence_monitor.{h,cpp}`）**：注释与 `LoopbackSilenceConfig::threshold_dbfs` 默认值由旧口径 2 kHz/−55.0 dBFS 改为冻结口径 4 kHz 探针、阈值 −54.0 dBFS、保持 5 帧（50 ms）、tone-present −52.0 dBFS，并引用 `DEC-P6-005` 修订 2 与 `evidence/p6/brg-e4-freeze.json`；harness 默认值由 B 组处理，未触碰。
4. **F9（校准摘要 JSON）**：`probe4k-20261227-001234-summary.json` 的 `margin` 用本摘要逐 trial 聚合值按 −54.0 dBFS 重算裕量（`-48.09-(-54.0)=5.91` dB、`-54.0-(-60.72)=6.72` dB），`frozen_threshold_dbfs` 改为 −54.0，旧值 −62.0 保留为 `superseded_frozen_threshold_dbfs` 并标注 `superseded_by: evidence/p6/brg-e4-freeze.json` 与说明；未动设备。EV-BRG-007/008 引用可追溯且与冻结文件同版本可复算。
5. **F2/S-7（`adr/ADR-INDEX.md`）**：ADR-021 状态改为 `Accepted（2026-12-26 POC 数据后终裁，DEC-P6-003；路线 B 保留 POC-only，OQ-07 待门禁签字后关闭）`。
6. **S-4（`EV-BRG-POC-001.md`、`docs/13`、`evidence/p6/README.md`）**：POC 六维对照/长时 smoke/运行期加载卸载及 docs/13 台账、OQ-07 进展行等级由「E4 目标机受控 null-sink 回环」改标为「受控数字回环（非物理声学边界，非 TEST ID）/适配器 E3」，明确不等同 docs/23:16 E4 外放 + 外部回采；docs/13 台账结构与 `validate.py` 校验保持通过。
7. **F10（`evidence/p6/README.md`）**：补 `EV-BRG-POC-001` 行（置于表首）。
8. **F11（`lifecycle/P6/02`、`04`）**：元数据「最后更新时间」→ 2026-12-27。
9. **S-6/F3 记录预留**：profile `bargein` 配置节与 harness 标定参数 flag 暴露由 B 组处理；仅在 `lifecycle/P6/04` 预留 DEC-P6-010 行位，本文不写该 DEC 内容。
10. **验证**：`npm run test:native:model-services`、`npm run test:native:aec`、`npm run check`、`.venv/bin/python scripts/validate.py` 全绿（见提交与报告）。

## P6 评审修复 C（p6/fixc）：E4 TTS 模型目录预检展开修复

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-27 | **FixP6C：真实 TTS 播放素材合成端到端已验证**（模型目录预检与 provider 同口径展开） | `scripts/acceptance/brg-e4-tts.ts`、`tests/unit/brg-e4-tts.test.ts`、`evidence/p6/corpus/README.md`、`lifecycle/P6/02-IMPLEMENTATION-LOG.md` | P6 评审遗留：`synthesizeTtsPcm` 预检 `existsSync(args.ttsModelDir)` 不展开 `~`/`${HOME}`/`${DIIS_ROOT}`，而 `TtsServiceProvider` 拒绝硬编码家目录绝对路径，两种写法都失败，阻断 Phase B 001/002/009/010 真 TTS 播放素材路径 | 新增 `preflightTtsPlaybackPaths` 复用 `resolvePortablePath`/`resolveServiceBin`；`ttsServiceBin` 兼容相对路径与可移植展开；硬编码家目录、`/tmp`、缺目录/二进制仍拒绝；单元测试覆盖；真实 ltvox 合成 PCM 验证通过（PCM 仅落持久盘缓存不入库）；冻结 schema/P3 零改动、无出声测量 | 见 p6/fixc 提交 |

### p6/fixc 偏差与决策

1. **根因与修复（`brg-e4-tts.ts`）**：预检改为 `preflightTtsPlaybackPaths(args, env, fs)`——服务二进制经 `resolveServiceBin`（相对路径保持相对、`~`/`${HOME}`/`${DIIS_ROOT}` 展开、`/tmp` 拒绝），模型目录经 `resolvePortablePath`（`baseDir=env.DIIS_ROOT`、`mustExist=true`、`forbidTmp=true`，与 `resolveTtsLaunchConfig` 的 `--model-dir` 完全相同口径），因此硬编码用户家目录仍被拒；`defaultTtsModelDir()` 保留 `LTVOX_MODEL_DIR` 原值（含 `~/…`）交预检/provider 展开；runbook 已更新推荐写法与拒绝口径。
2. **端到端实测（FixP6C：真实 TTS 播放素材合成端到端已验证）**：纯 CPU、不出声；worktree 构建 `build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service`（`DIIS_BUILD_MODEL_SERVICES=ON`、`DIIS_BUILD_LTVOX_TTS=ON`，上游 pin `811d669b…`），模型目录用可移植写法 `~/…/ltvox-esp32c3/models`，调用 `ensureTtsPlaybackPcm` 合成 `evidence/p6/brg-e4-freeze.json` 的 `v10.tts_playback`（8 句）。产物 `playback-c8f776a1a2c42748-ltvox-01-s1.pcm` 落持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/brg-playback-tts/`（不入库）：**2,619,600 B，`duration_ms=27288`**（48 kHz mono s16le），**`sha256=4f775649de8bacd1674a5df470198e2409ba4cec6afdada8efc1c29acfd97a6d`**（前 16 位 `4f775649de8bacd1`），**RMS −22.28 dBFS**，峰值 −2.92 dBFS，非零样本占比 0.9012（非全静音）。meta 的 `manifest_sha256`（`c8f776a1a2c42748…`，与冻结清单及 `ttsManifestSha256` 一致）、`sha256`（与磁盘文件及 `playbackPcmSha256` 一致）、`bytes`/`duration_ms`/`format` 全部自洽；二次调用 `cache_hit=true` 且摘要一致。
3. **验证**：`node --test --experimental-strip-types tests/unit/brg-e4-tts.test.ts`（覆盖 `~/`、`${HOME}/`、`${DIIS_ROOT}/`、相对模型目录展开，硬编码家目录/`/tmp`/缺失目录/缺二进制拒绝，`defaultTtsModelDir` 保留 `LTVOX_MODEL_DIR` 写法）；`npm run check` 全绿；冻结面零改动、无音频/PCM 入库。

## P6 软件仿真（p6/sim）：虚拟声学回路 + 仿真语料 + 003/007-008 首批 E3 实测（DEC-P6-013）

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-27 | **P6 软件仿真首批**：纯 CPU 虚拟声学回路（null-sink + module-loopback + 自有流重连 + `pw-play --target=0` 近端注入）、真实 ltvox TTS 仿真语料生成（40 takes・`zh-barge-sim`）、003/007-008/smoke E3-sim 实测与 E3 证据登记 | `scripts/acceptance/brg-e4-sim.sh`（新建）、`scripts/acceptance/brg_e4_sim_lib.py`（新建）、`scripts/acceptance/brg-e4-sim-relink.py`（新建）、`scripts/acceptance/zh-barge-sim-gen.ts`（新建）、`scripts/acceptance/brg-e4-driver.ts`（仅 `--simulation`/`--sim-near-end-sink` 分支）、`scripts/acceptance/brg-e4.py`（`--simulation`）、`scripts/acceptance/brg-e4-tts.ts`（导出 `synthesizeTtsTexts`）、`scripts/acceptance/zh_barge_lib.py`/`zh-barge-verify.py`（`--simulation` 分支）、`evidence/p6/corpus/zh-barge-takes.schema.json`（`simulation` kind/块）、`evidence/p6/brg-e4-sim-freeze.json`（新建，`recorded_at=2026-12-27T08:47:35+08:00` 先于数据）、`evidence/p6/sim-{003,007-008,smoke}.json`、`evidence/p6/EV-BRG-SIM-001.md`（新建）、`tests/python/test_brg_e4_sim.py`（新建 14 例）、`tests/unit/zh-barge-sim-gen.test.ts`（新建 6 例）、`package.json`（`eval:brg:sim`/`eval:zh-barge:sim-gen`/`eval:zh-barge:sim-verify`）、`docs/23`、`evidence/p6/corpus/README.md`、`lifecycle/P6/{02,03,04}`、`docs/13`、`evidence/p6/README.md`、`docs/11`/`tests/acceptance-test-matrix.md`（仅证据列注记） | 工单 #79 后续 / 负责人「实际录制不便，用软件模拟」裁决（DEC-P6-013）；E4 物理设备项仍待时间窗，先交付可复现 E3 仿真管线与首批数据 | 见下节「p6/sim 偏差与决策」；E4 状态 token 未改（003/007/008 BLOCKED，001/002/009/010 PLANNED/NOT RUN）；无音频入库 | 见 p6/sim 提交 |

### p6/sim 偏差与决策

1. **DEC-P6-013 裁决口径**：负责人 2026-12-27 裁决「实际录制不便，用软件模拟」；仿真证据为 **E3 级，非 E4**；不改变任何 TEST-BRG 判据/阈值/样本量/设备项门槛；E4 保持 BLOCKED/PLANNED；仿真专用标定参数独立写 `evidence/p6/brg-e4-sim-freeze.json`（`recorded_at=2026-12-27T08:47:35+08:00`，早于数据；阈值/仪器/样本量与正式 freeze 一致，未放宽）。
2. **虚拟声学回路（纯 CPU）**：`diis-sim-playback` / `diis-sim-mic` 自建 null-sink + `module-loopback`（`diis-sim-playback.monitor` → `diis-sim-mic`，`latency_msec=5`）；近端注入 `pw-play --target=0` + 自有端口 `pw-link` 到 `diis-sim-mic:playback_{FL,FR}`（从不自动连物理默认 Sink）。目标机 WirePlumber 0.5.14 忽略显式 target（`pipewire_playback_sink.cpp:55-63`），`brg-e4-sim-relink.py` 只断开/重连自有 `diis_barge_in_harness:output_*`/`:input_*` 端口；不触碰物理默认路由、音量、他人 null-sink 或系统配置。模拟路径衰减 0.25（−12.04 dB）以线性等效施加于播放源电平（`playback_tone_level=0.225=0.9×0.25`；`module-loopback` 单位增益；不使用设备/流音量 API，避免持久 stream-restore 写入）。
3. **驱动/分析最小分支**：`brg-e4-driver.ts` 新增 `--simulation`（`env_level=E3-sim`、近端播放走 `--target=0` + 自有端口 relink、仿真 takes 清单 `manifest_kind=simulation` 分支）；`brg-e4.py --simulation` 调 `brg_e4_sim_lib.adapt_simulation_summary` 强制 `env_level=E3-sim`/`evidence_level=E3`/`formal_e4=false`/`claims_e4_pass=false`/`verdict=SIM_PASS|SIM_FAIL|SIM_INFO`（`verdict_raw` 保留），并合并治理快照；正式 E4 分支行为不变（回归单测通过）。
4. **仿真语料（`zh-barge-sim`，不入 git）**：`scripts/acceptance/zh-barge-sim-gen.ts` v1.0.0 seed 20261227：`barge-true` 20 条用真实 ltvox TTS（`diis-tts-ltvox-service`，engine=ltvox，voice `ltvox-01`，style 1，48 kHz mono s16le，经 `brg-e4-tts.ts` 导出的 `synthesizeTtsTexts`），`barge-nonvoice`/`barge-bg` 20 条用确定性合成（cough/keyboard/cup_clink/door/background_voice/tv）；`takes.json` 标 `manifest_kind=simulation`、`simulation=true`、`evidence_level=E3`、`formal_e4=false`、`tts_synthesis_allowed=true`（实际值）、generator/seed/params、capture_session（`diis-sim-playback`/`diis-sim-mic.monitor`）。`zh-barge-verify.py --simulation` 校验 40/40 全过（TOTAL_FAIL 0）；不带 `--simulation` 拒收；正式 `recorded`/`smoke-synthetic` 规则零放宽（schema 与 check_takes 分支测试覆盖）。
5. **首批 E3 实测（EV-BRG-SIM-001）**：`smoke`（校准）：音调 −34.63 dBFS / 静音 −120.0 dBFS / 最坏裕量 85.37 dB（`SIM_INFO` 不计分）；`003`：Web/CLI 各 20/20 夹具确证（3 kHz 峰值 −0.92 dBFS，512/513 帧 ≥−56）、回声真实进入 capture（4 kHz 中位 −34.63 dBFS，1538/1557 与 1530/1546 帧 ≥−52）、门控 40/40 窗口 `AEC_UNAVAILABLE` + `interrupt=false`、`auto_interrupts=0`、终态 `SILENT`、显式停止静音 99.285/97.436 ms、账本恒等成立（unwritten 201、drain_zero 6）→ `SIM_PASS`；`007-008`：30/30 trials ok（low/mid/high 各 10），Stop Accepted p50=0.923 / p95=0.975 ms（≤50 ms），Physical Silence p50=82.613 / p95=104.427 ms（≤250 ms），回执完备 100%、恒等违例 0 → `SIM_PASS`。均为 E3 仿真数字，不写 E4 验收表。
6. **隔离与验证**：脚本仅加载/卸载自建 3 个 module id（trap 覆盖 EXIT/INT/TERM）；各轮 `governance` 记录默认 Sink/Source 不变、只读音量 0.06/0.50 不变（`restored_on_drift=false`）、模块集合前后一致、自有模块/节点/harness 残留 0、物理默认 Sink 保持 SUSPENDED。单测：`tests/python/test_brg_e4_sim.py` 14 例、`tests/unit/zh-barge-sim-gen.test.ts` 6 例；`npm run check`（lint/lint:python/typecheck/test:unit/test:python/validate:docs）全绿；无音频/PCM 入库。
