# ADR-020 P5 TTS 服务进程、段修订窗口与播放消费边界

> 文档版本 0.3.0 ｜ 状态：Accepted ｜ 更新：2026-12-26 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)


## 状态


Accepted（P5 设计裁决经项目负责人 `/grill-with-docs` 质询确认，2026-12-26；规格基线已批准并发布 spec issue #55，进入工单拆分后实施）

## 背景


P5 交付「流式合成可替换」的 TTS Provider，对外类型严格使用 P1/P2 冻结的 `TTSProvider`/`TTSSession`/`TtsSegment`/`TtsEvent`（[diis-v0.3.schema.ts](../schemas/diis-v0.3.schema.ts)），进程与 IPC 遵循 [ADR-008](ADR-008-PROCESS-AND-IPC.md) 与 [ADR-019](ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md)，Chotu 边界遵循 [ADR-011](ADR-011-AUDIO-WORKER-LANGUAGE-AND-CHOTU-BOUNDARY.md)。

上游 LtVox（`ltvox-esp32c3` pin `811d669`，Apache-2.0）与 P3 现有播放内核的已核实事实：

1. 上游权重（约 1 MB）随仓库附带，固定权重不可重训；仅支持 3 个固定声线（01 男、02/03 女）与 `style` 0–3，无 speaker embedding、无克隆能力；`ch8_say_utf8` 公开签名无语速参数，`speed` 仅为内部私有布局字段。
2. 上游固定输出 16 kHz 单声道 PCM16（每次回调 200 样本），输入为一次性完整 UTF-8 文本、音频增量回调；`request_id` 被上层封装忽略，全局指针与共享 arena 非重入（RK-13）；Sink 回调返回非零导致返回 `-15`（取消与真实 Sink 故障共码，[docs/03](../docs/03-DIIS-0.3-INTERFACE-SPECIFICATION.md) 已规定须以内部取消标志区分）。
3. 仓库现状核查（2026-12-26）：P3 的 `PipeWireDeviceBackend` 只含 `PW_DIRECTION_INPUT` 采集流，无 `PW_DIRECTION_OUTPUT` 播放流；`PlaybackController` 仅为 2 s 内存 `FrameRing` + `StopState`（`Running → StopAccepted` 不可逆、无 reset）内核，`diis-playback-cli` 只在自建内存环上自测；`FrameRing::push` 满环采用 **drop-oldest** 策略并返回 `true`，物理容量 `kPlaybackRingFrames=256` 帧为 2.56 s（逻辑基线 `kPlaybackStagingSeconds=2` 为 200 帧）。

## 问题


1. 如何在不复制无 LICENSE 的 kit 源码、不改动上游仓库的前提下，在 x86_64 编译上游 ESP-IDF 工程中的合成引擎并保证进程隔离？
2. `TtsSegment`（`segment_id` + `revision` + `text` + `final`）在「上游一次吃整段文本」的模型下如何解释，才能既不产生增量拼接歧义、又不因句首重合成把已播前缀复读一遍，同时符合 `docs/05` 状态机（revision 仅允许作用于未提交段、`cancel` 为 session 级终止态）？
3. 如何把 `-15` 的正常取消、revision 替换引发的段内中止与真实 Sink 故障区分开？
4. TTS 格式契约（`output_formats`）与 P3 固定 48 kHz/2ch 播放几何如何对齐，且在 P3 没有 PipeWire 输出端、`FrameRing` 满环丢最旧、`PlaybackController` 停止不可逆三个现实约束下，如何不丢样本、不死锁地通过 E4 播放验收？

## 决策


1. **每会话独占 OS 进程与托管生命周期**：服务二进制命名沿用 `docs/03` 的 `diis-tts-ltvox-service`，位于 `native/services/tts-ltvox/`。`src/tts/` 的 `TtsServiceProvider` 为会话工厂，每次 `open()` 内部经 `spawnTtsService` 新拉起一个独立子进程（0700 `mkdtemp` socket 目录、UDS 控制面复用 P3 长度前缀 JSON 帧 + `SO_PEERCRED`，数据面用服务侧 memfd SPSC ring + `/proc/<pid>/fd` 附着或 `SCM_RIGHTS`，PCM 永不进 JSON）。`TTSSession.close()`/`cancel()` 或 `open` 失败精确回收该子进程（SIGTERM，1 s 超时 SIGKILL）与临时文件；一个 `TtsServiceProvider` 可同时持有多个活跃 session（各自独占进程）。进程内单合成 worker 线程串行 FIFO 消费队列。
2. **上游只读引用与自有桥接 TU**：`DIIS_BUILD_LTVOX_TTS` 默认 OFF（CI 零上游源码/权重依赖，跑 `FakeTtsEngine` 与 TS Mock 契约测试）。开启时经 `LTVOX_UPSTREAM_DIR` 指定上游 checkout 并校验 commit 为 `811d669b07eebcf96c9ad2b72fa022823eeef1c5`；DIIS 自写 CMake 仅编译上游 `main/engine/` 必要源文件，配 DIIS 侧最小 `esp_timer.h` shim 与从零编写的桥接 TU（自管 arena、`ch8_voc_buf` 与 speaker 绑定），不 vendor 上游进 git、不复制 kit 代码、不触碰 Chotu 目录。模型/词库/权重路径全部经配置或环境变量传入，缺失或位于 `/tmp` 一律拒启（ADR-014/ADR-016）。
3. **全量快照与未提交 revision 窗口**：`TtsSegment.text` 为该 revision 的**全量文本快照**。「段已提交」定义为**该 segment 已向事件流发出任一 `audio` 事件**。仅在未发出 `audio` 前，同 `segment_id` 更高 `revision` 的 `speak` 可替换文本：若旧 revision 正在合成，使用**段内内部中止令牌**（区别于 session cancel）使旧 `ch8_say_utf8` 的 Sink 返回非零，状态迁移为 `docs/05` 的 `GENERATING → GENERATING`，旧 revision 未发事件与完成事件全部丢弃；若仍在队列中则直接替换内容。已发出 `audio` 后的更高 revision `speak` 立即 reject `INVALID_ARGUMENT`。`final=true` 的当前 revision 音频全部产出后仅发一次对应 `revision` 的 `segment_done`（状态进 `COMPLETE`），此后该 segment 拒绝再 `speak`；`final=false` 正常发 `audio` 但不发 `segment_done`。`speak()` 入队成功即 resolve（非阻塞）；参数错误直接 reject Promise，不发 `TtsEvent.error`。`end()` 拒新 `speak`、排空已接受队列后结束事件流并 resolve。
4. **session 级取消与 `-15` 精确映射**：`TTSSession.cancel(reason)` 是 session 级终止操作：置 session 原子取消标志、清空待发队列、中止当前合成并令状态进入 `CANCELLED`（`docs/05` 终止态，不可回 `GENERATING`），客户端立即停止派发事件并回收子进程，Promise resolve 后零后续 `TtsEvent`（含 `segment_done`/`error`）。桥接层维护「session 取消标志 + 当前活跃内部合成序号 `attempt_id`」，Sink 回调核对 `attempt_id` 并检查取消标志，返回非零触发上游 `-15`；仅 **session 取消标志置位** 的 `-15` 判为正常取消，其余非零负码（含非取消态 `-15`、`-14` 等）一律不伪装成取消：非取消态 `-15` 与推理/进程故障映射 `UNAVAILABLE`，进入 `FAILED`（终态）。**严禁自动重试或自动重合成已发出过 `audio` 的文本**。
5. **声线、语速与输入标签约束**：`voice_id` 映射固定 3 声线（01 男、02 女、03 女），`style`（0–3）由服务配置指定；`open` 时 `voice.rate` 仅接受 `1.0`，非 `1.0` 拒绝并返回 `UNSUPPORTED`（`retryable:false`）；`open({voice})` 绑定 session 默认声线。`speak` 文本若包含 `[01]`/`[02]`/`[03]` 声线控制标签（方括号包裹声线号的模式）则 reject `INVALID_ARGUMENT`，不透传上游标签以免绕过 `voice_id`。`REQ-TTS-001` 的语速诉求作为已披露偏差记录于 `lifecycle/P5/04` 与 OQ-12，留待支持语速的后续候选。P5 非目标：音色克隆、模型微调/重训、Genshin 语料训练、编排层文本切句、Playback Lease 多源仲裁与 Protected Barge-in 决策。
6. **格式与重采样归属**：原生输出 16 kHz mono s16le，`output_formats` 声明 `{16000, 24000, 48000} × channels=1 × "s16le"`；重采样在 **TTS 服务引擎出口**完成（确定性带限上采样，内部目标时长误差 ≤0.5%，严于验收 1%）。`open({format})` 请求不在 `output_formats` 内则 reject `UNSUPPORTED`。TS `src/tts/` 客户端零信号处理（不重采样、不扩声道、不切 10 ms 帧），原样上抛 `TtsEvent.audio`。
7. **P5 补 PipeWire 输出消费者、背压门控与 generation 过滤**：在 `native/audio-worker/` 新增独立的 `pipewire_playback_sink.*`（`PW_DIRECTION_OUTPUT` S16LE/2ch/48kHz，`on_process` 从 staging pop 帧，仅在 `DIIS_BUILD_PIPEWIRE_BACKEND=ON` 构建），不修改 P3 `FrameRing`、`PlaybackController` 与 `PipeWireDeviceBackend` 既有代码。E4 播放由 native 播放驱动（TS 验收脚本将 `TtsEvent.audio` PCM 经二进制管道转发给它，native 侧统一转 48k/2ch 10 ms 帧）组合完成：
   - **背压门控**：单生产者提交前检查 `staging.size() < 200`（2.0 s 逻辑水位），满则等待消费者腾出槽位，绝不往满环 `push`，确保 `FrameRing::dropped()` 增量恒为 0、驻留缓冲 ≤2.0 s。
   - **取消/切换隔离**：驱动维护原子 `playback_generation`，每次切换或取消在途播放递增之，提交帧写入 `FrameHeader.generation`；PipeWire sink 仅输出当前活跃 `generation` 的帧，旧 `generation` 帧 pop 即丢弃并计数 `discarded_stale_frames`。因此切换无需调用 `PlaybackController::explicit_stop()`（保持 `Running` 可继续提交新实例），避免 `StopAccepted` 锁死。`explicit_stop()` 仅用于终结整个播放会话（此后控制器作废，再播须新建 staging 与控制器）。007「重叠样本=0」以**写入 PipeWire 输出的逐帧样本流中无旧/新实例区间重叠**判定，并附停播证据与真实听测。

## 替代方案


- **一个 `TtsServiceProvider` 实例永久绑定单个子进程且仅允许一个未关闭 session**：限制多余，且 `cancel` 后服务进程必须重建，增加上层心智负担，否决。
- **直接调用 `PlaybackController::submit` 把 PCM 推进 `FrameRing` 不预检容量**：触发 `FrameRing` drop-oldest 静默丢未播语音，且驻留可达物理环 2.56 s 违反 002「≤2 s」，否决。
- **007 切换用 `PlaybackController::explicit_stop()` 停旧实例**：`StopAccepted` 不可逆导致新实例 `submit` 永久失败，否决。
- **`TtsSegment.text` 作为增量片段追加**：上游一次吃完整文本，增量追加在 revision 推翻时难以切分已播/未播边界并易产生复读，否决；改用全量快照加未提交窗口。
- **允许已播 segment 的更高 revision 从头重合成**：已播前缀会被重念一遍，违反 `docs/05`「已 SUBMITTED 段接受 revision」为非法转换，否决。
- **用 `pw-play`/`paplay` 外部命令播临时文件**：无法精确控制 2.0 s staging 水位、消费游标、generation 过滤与切换零重叠，否决。
- **把上游源码 vendor 进 DIIS git 或复制 kit `g6_bridge.cpp` 进仓库**：上游 pin 可由本地/缓存目录只读引用，vendor 增加仓库维护面；kit 无 LICENSE 且代码含硬编码路径，严禁复制，否决。

## 优点


- 会话级进程独占彻底消除上游全局 arena 与忽略 `request_id` 的交叉污染（RK-13），崩溃只影响单个 session，且与 007「两独立 OS 实例切换」天然契合。
- revision 替换窗口与 `docs/05` 状态机（`GENERATING → GENERATING` revision、`已 SUBMITTED 段接受 revision` 非法）逐字对齐；session 级 `cancel` 与内部 revision 中止分离，`-15` 映射不再有歧义。
- 播放侧在不触碰 P3 已冻结代码的前提下消除了 drop-oldest 丢样本、`StopAccepted` 锁死和 2.56 s 物理环超 2 s 三类隐患。
- CI 默认零上游源码/权重/PipeWire 依赖，与 P4 `DIIS_BUILD_SHERPA_ASR` 模式一致；模型路径参数化、缺失拒启，满足可移植性（ADR-016）。

## 缺点


- `TtsServiceProvider` 需管理子进程生命周期（spawn/回收/孤儿防护），且每 session 一个进程比共享进程多占进程句柄（LtVox 权重仅约 1 MB、单 session RSS 很小，实测后披露）。
- `final=false` 不发 `segment_done` 对调用方有约束（标准用法须以独立 `segment_id` + `final=true` 提交完整句子），需在客户端文档与示例中写明。
- 播放背压预检依赖单生产者前提；若未来多生产者向同一 `PlaybackController` 并发提交，必须加外部串行化锁（P5 驱动本身单线程提交，天然满足）。

## 接口影响


- `schemas/diis-v0.3.schema.ts` 与 5 个冻结 JSON Schema **零改动**；`ProviderCapabilities.output_formats` 按本 ADR 决策 6 如实声明。
- 内部控制面使用 `tts.*` 命名空间（不进公开 `docs/03` 冻结接口表），协议细节见 `docs/20-TTS-PROVIDER-DESIGN.md`。
- `src/testing/mocks/mock-tts.ts` 需做一处语义对齐：当 `segment.final !== true` 时不发 `segment_done`，以便与真实 `src/tts/` 客户端共用同一套契约断言（不改 Mock 接口签名）。
- `scripts/_data.py` 与 `docs/11-ACCEPTANCE-TEST-SPECIFICATION.md` 仅修订 `TEST-TTS-001`、`TEST-TTS-002`、`TEST-TTS-005` 的量化判据文本（不新增 Test ID），`tests/acceptance-test-matrix.md` 状态在实测前保持 `PLANNED`。

## 迁移策略


P5 在 `p5/tts-provider` 分支一次性落地，完成后经独立门禁签字（`lifecycle/P5/05`）再走 PR 合入 `main`；P6 入口要求 P4 与 P5 均已签字通过。第二真实候选 `vits-melo-tts-zh_en`（MIT）仅用于离线同集评估与 OQ-12 TTS 侧收口，不进入 P5 实时服务进程；若未来引入第二实时 TTS 引擎，实现同一引擎接缝并经 Provider Registry 以独立 session/进程替换即可，`docs/20` 与冻结契约均无需改动。

## 验收要求


- `TEST-TTS-003`、`TEST-TTS-005` 在 CI（E3，`FakeTtsEngine` + Mock 共用契约断言）PASS：未提交 revision 替换旧块提交数=0，session `cancel` resolve 后零后续 `TtsEvent`，正常取消的 `-15` 不被映射为 `UNAVAILABLE`。
- `TEST-TTS-001/002/004/006/007` 在目标设备（E4，`LtVoxEngine` + 真实 PipeWire 输出消费者）PASS：`001` 首包 p95 ≤ 1.0 s（Proposed 阈值按 `docs/11` 冻结规则执行）、`002` 快合成欠载=0 且 `dropped`=0、峰值驻留 ≤2.0 s、`004` 前沿违例=0、`006` 24k/48k 协商时长误差 ≤1%、`007` 双独立进程实例切换重叠样本=0。
- E3 故障注入覆盖首包/块间超时、`Sink` 非取消态非零返回、运行中 kill 子进程、取消后迟到块过滤，且所有测试在 `finally` 中清理子进程、socket 与临时目录。
- 非 `1.0` 的 `rate`、非声明格式、`[01]` 类标签文本的拒绝路径均有行为测试；E3 证据不冒充 E4。
