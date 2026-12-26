# P5 TTS Provider — Implementation Log

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [记录](#记录)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P5 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | P5 实施工单代理（工单逐条记录） |
| 关联任务 | P5.1; P5.2; P5.3; P5.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-TTS-001, TEST-TTS-002, TEST-TTS-003, TEST-TTS-004, TEST-TTS-005, TEST-TTS-006, TEST-TTS-007 |
| 相关 Commit | N/A |

## 记录

P5 进行中：V1（#56）已完成并本地合入 `p5/tts-provider`（E3 口径，不含真引擎/播放）；V2（#57）段队列与 revision 语义本地提交（`p5/v2`），已合入当时 `p5/tts-provider` tip（含 V5/V6/V11）后复验全绿；V3（#58）session 取消/结束/关闭与 `-15` 三态区分本地提交（`p5/v3`），合入 tip 后复验全绿。

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | P5-V1 TTS 服务骨架、Fake 引擎与单段流式 PCM 闭环（#56） | `native/services/tts-ltvox/`、`src/tts/`、`tests/contract/tts-*.ts`、`examples/tts-demo.ts`、`scripts/demo/tts-e2e.sh`、`package.json`、`native/CMakeLists.txt` | 纵向切片打通 spawn→握手→tts.open/tts.ring→单段 tts.speak→audio_ready/segment_done→memfd PCM 消费→close 回收全链路；`DIIS_BUILD_LTVOX_TTS` 默认 OFF，Fake 引擎 CI 零上游依赖 | ctest `diis_tts_tests` 13 例；`tests/contract` 全套 71 pass/3 skip，Mock 与真实子进程共用 `tts-conformance.ts` 同一套断言（E3）；`npm run demo:tts` 可用；`npm run check` TOTAL_FAIL 0 | 7c78679 |
| 2026-12-26 | P5-V2 段队列、revision/final 语义与参数校验（#57） | `native/services/tts-ltvox/{session.h,session.cpp,connection.cpp}`、`src/tts/provider.ts`、`src/testing/mocks/mock-tts.ts`、`tests/contract/tts-{conformance,session-lifecycle,real-service}.test.ts`、`native/services/tts-ltvox/tests/tts_tests.cpp`、`docs/20-TTS-PROVIDER-DESIGN.md` | 服务端单 worker FIFO 段队列 + 全量快照 revision 窗口（未提交可替换、在途走内部 `attempt_id` 中止令牌、已发 audio 后拒绝）+ `tts.end` 提交窗 + open/speak 边界参数校验（三声线白名单、语言、格式、空文本、声线标签）；Mock 同步实现同一套段队列/revision 语义 | ctest `diis_tts_tests` 29 例（含满环停写下的 queued 替换、GateEngine 在途中止零提交、attempt_id 单调）；`tests/contract` 全套 104 例中 98 pass/6 skip，TEST-TTS-003（E3）断言在 Mock 与真实子进程双路径同套通过；`npm run check` TOTAL_FAIL 0；本切片只做 submit-window，事件流终态与 `tts.ended`/`tts.cancel` 归 #58 | 03305e1（docs 回填 b5023ab；补测断言随后一提交，均已合入 `p5/v2`） |
| 2026-12-26 | P5-V5 LtVox 上游桥接移植、真引擎三声线合成与模型加载拒启校验（#60） | `native/services/tts-ltvox/`（`ltvox_bridge.*`、`ltvox_engine.*`、`ltvox_host_shim/esp_timer.h`、`ltvox_upstream.cmake`、`selfcheck/`、`CMakeLists.txt`、`main.cpp`、`engine.h` 增 `make_ltvox_engine()` 声明）、`native/CMakeLists.txt`（`DIIS_BUILD_LTVOX_SELFCHECK`）、`tests/contract/tts-ltvox-service.test.ts`（新建 opt-in）、`package.json`（`test:ltvox:target`）、`evidence/tts/`、`docs/13` | DIIS 自写 CMake 只读编译上游 pin `811d669`（Apache-2.0）`main/engine/` 最小源集（live8/stream8/text8 + `CH8_RING`/`CH8_DMA_FRAMES=1`/便携 `CH8_C3_TILES`），桥接 TU 定义 `ch8_speaker01..03` 并加载校验全部 blob（magic/尺寸/引擎 loader 全量校验、`/tmp` 与 `/var/tmp` 拒启、无权重硬编码路径），`LtVoxEngine : ITtsEngine` 先 `ch8_voice_select` 再 `ch8_say_utf8` 经 Sink 逐 200 样本出 16k mono s16le，`ch8_voice_bytes()=94,624 B` 启动打印 | ctest `diis_tts_ltvox_reject_tests`（无 .git / 非 pin HEAD / engine dirty 三例拒配 + 阳性对照）在 OFF/ON 两种构建均 100% passed；`diis-ltvox-selfcheck` 三声线 rc=0 非零 PCM（82,200/82,800/92,800 样本）；service+真实客户端三声线 E4（EV-TTS-001，含恰一次 `segment_done`、零 error、模型缺失/坏 magic/`/tmp` 三类拒启 exit 2）；默认构建 `npm run check` TOTAL_FAIL 0、契约全套 77 项 71 pass/6 skip | a26542c |

| 2026-12-26 | P5-V6 服务出口重采样与 16k/24k/48k 格式协商（#61） | `native/services/tts-ltvox/`（新建 `resampler.*`、`tests/resampler_tests.cpp`；`session.*` 出口挂钩与协商集扩容、`CMakeLists.txt` 增 TU）、`src/tts/`（`provider.ts` 协商集、`protocol.ts` `TtsControlError.retryable`）、`tests/contract/tts-resample.test.ts`（新建）、`tests/contract/tts-real-service.test.ts`、`tests/contract/tts-ltvox-service.test.ts`（capabilities 期望同步）、`docs/20` §数据面与格式转换 | 引擎出口确定性窗 sinc 多相插值（16k 位精确直通；24k ×3/2、48k ×3，整数 L/M 相位抽头表、跨调用相位游标，分块喂入逐字节不变；边界零延拓，总样本数 `ceil(N·L/M)`）；协商集双侧扩容并对非集内格式（`f32le`/2ch/32000/44100 等）在 spawn 前拒 `UNSUPPORTED`（`retryable:false`、无 post-open error）；出口块默认 960 输出样本/块，尾块实际长度，`chunk_index` 递增；TS 客户端零信号处理原样透传 | ctest `diis_tts_tests` 22 例全绿（含重采样正弦主频/幅度/镜像/时长/确定性单测与 48k 会话级环级断言）；`tests/contract` 全套 81 pass/0 fail/6 skip（新增 `tts-resample.test.ts` 10 例：合法格式逐 chunk `AudioFormat` 一致 + 字节数核对、200 样本粒度对齐、16k ramp 逐样本透传、两次运行逐字节一致、wire 头协商率对账）；E3 口径，不产出 E4/TEST-TTS-006 数字 | 本分支 `p5/v6` |
| 2026-12-26 | P5-V11 中文 TTS 音质与第二候选离线评估工具链、自动跑批与盲听包（#66） | `scripts/acceptance/tts-eval-*.py/.sh/.cpp`（新建 9 个评估脚本/工具）、`tests/python/test_tts_corpus.py`（新建）、`evidence/tts/`（`corpus/tts-eval-corpus.json`、`tts-corpus-manifest.schema.json`、`tts-batch-manifest.schema.json`、`raw/ltvox-0{1,2,3}-batch.json`+`ltvox-batch-run-index.json`、`raw/melotts-*.json`、`raw/cer-*.json`、`raw/blind-pack-manifest.json`、`raw/loudnorm-stats.json`、`P5-V11-EVAL-REPORT.md`、`blind-answer-sheet.md`、`README.md`）、`package.json`（`eval:tts:*` 9 个脚本） | 按 docs/21 落地纯自动化评估链：冻结自建 120 条四子集清单（清洗规则+种子 20261226+`corpus_sha256=f490f03b…`，字节级可复现并由单测断言、与 P4 ASR 源文本去重）；LtVox 经已验收 `diis-ltvox-selfcheck` CLI 接缝三声线×120 句串行跑批（16k/mono/s16le WAV 落持久盘 `<EVAL_ROOT>/`，不入库；15 s 跑完 360 条，mean_rtf(offline)≈0.0103–0.0106，权重 pin+SHA-256 记录）；MeloTTS `vits-melo-tts-zh_en`（MIT，159.5 MiB，包/`model.onnx` SHA-256+URL 记录）用 sherpa-onnx 1.13.8 C API `OfflineTts` 离线同集 120/120（num_threads=1、mean_rtf≈0.594、mix 词表 OOV 0/31）；参考 CER 走 P4 已验收 ASR 链（`--pace offline`、复用 `asr_normalize.py`/`asr_metrics.py`、`normalizer_sha256` 与最差 5 条入库，LtVox 均值 0.1153–0.1328 vs MeloTTS 0.2752，仅作相对比较）；响度归一（RMS −20 dBFS/峰值 ≤ −1 dBFS，160 样本仅 1 条软限幅）+ 40 基准文本×4 候选=160 条随机盲序包+映射表（持久盘）+答题表模板，人工 MOS 与 OQ-12 结论留 #67 | 不新增 `TEST-TTS-*` 判据、不挂 E4 名义（离线评估口径）；`npm run check` TOTAL_FAIL 0、ctest 11/11（pre-commit 实测）；音频/权重零入库（git 状态与 `.gitignore` 双证） | 91d0afc |
| 2026-12-26 | P5-V7 PipeWire 输出消费者与背压/generation 播放驱动底座（#62） | `native/audio-worker/`（新建 `core/playback_driver.{h,cpp}`、`core/pipewire_playback_sink.{h,cpp}`、`cli/tts_playback_harness.cpp`、`tests/playback_driver_tests.cpp`、`CMakeLists.txt` 增 TU/测试/harness 目标）、`scripts/acceptance/`（新建 `tts-playback-selftest.sh`、`tts_playback_feed.py`、`tts_playback_verify.py`）、`package.json`（`test:tts:playback:target`）、`evidence/tts/`（EV-TTS-002 与 `raw/p5-v7-playback/`）、`docs/13` | 无 PipeWire 依赖的播放驱动底座：`BackpressureSubmitter` 提交前 `staging.size()<200` 逻辑水位预检（超时轮询+停止信号唤醒，杜绝 drop-oldest 触达，`dropped` 恒 0）；`PlaybackSinkCore` 按驱动原子 `playback_generation` 单调过滤（旧代 pop 即弃计 `discarded_stale_frames`、空环零填、逐帧输出账本、已提交/已消费前沿计数落新 TU）；`explicit_stop()` 仅终结播放会话（Stop Accepted≠Physical Silence 如实记录）；`pipewire_playback_sink`（`DIIS_BUILD_PIPEWIRE_BACKEND` 门控）以 `PW_DIRECTION_OUTPUT`/`Playback`/S16LE/2ch/48k + `pw_stream_set_active` 消费 staging 写真实 Sink；harness stdin 长度前缀 PCM 块（携带 generation）→ 16k 复用服务出口 `OutputResampler`/24k 确定性 x2/mono→stereo → 960 样本帧 → 提交器 → sink，导出统计 JSON+账本 JSONL；P3 `FrameRing`/`PlaybackController`/`PipeWireDeviceBackend` 零改动仅组合 | ctest `diis_playback_driver_tests` 10 例全绿、`npm run test:native:pipewire` 9/9（P3 既有播放测试零回归）、`npm run check` TOTAL_FAIL 0；目标机自测 PASS（EV-TTS-002）：物理默认 Sink 实时出声链路（`wpctl` 期间快照 `> SN6140 Analog:playback_*`，~240 ms 大 quanta 16–17 周期/4.1 s）、自建 null-sink monitor 内容判定 440 Hz 主峰 182.2×离带基线/RMS 0.266、快合成 `peak_staged=200` 且 `ring_dropped=0`、真机 A→B 切换 stale 99 帧零输出、终结停止 193 帧停止后排空如实记录、默认路由不变、自建节点残留 0 | 433b7aa |
| 2026-12-26 | P5-V3 session 取消/结束/关闭与 `-15` 三态区分（#58） | `native/services/tts-ltvox/{session.h,session.cpp,connection.cpp,service_wire.cpp,engine.h,fake_engine.{h,cpp},main.cpp,tests/tts_tests.cpp}`、`src/tts/provider.ts`、`tests/contract/tts-{conformance,session-lifecycle,real-service}.ts`、`docs/20-TTS-PROVIDER-DESIGN.md`、`lifecycle/P5/03-TEST-REPORT.md`、`docs/11-ACCEPTANCE-TEST-SPECIFICATION.md`、`tests/acceptance-test-matrix.md` | 接通 `cancel()` 全语义（终止标志先置→停派发→`tts.cancel`→回收子进程与临时文件→resolve 后零后续 `TtsEvent`、幂等）、桥接层 `-15` 三态单点裁决（取消标志 / 段内 `attempt_id` 栅栏 / 非取消故障）、`close()` 非 `GENERATING` 幂等会话关闭、`tts.end` 排空后发 `tts.ended` 关闭事件流，并给 `FakeTtsEngine` 增 `--fault-sink-error-after-chunks`/`--fault-sink-hold-at-callback`/`--fault-sink-hold-ms` 注入触发点，交付 TEST-TTS-005 E3 全套量化判据 | `tts.cancel` 不再是 UNSUPPORTED 桩；`tts.stats` 新增 `cancel_count`/`sink_fault_count`；`end()` 的 Promise 改为排空后 resolve（与 P2 Mock 同语义）；已记录的 `CANCELLED`/`FAILED` 终态不再被 `close()` 覆写；契约取消断言 Mock 与真实子进程双路径同套通过 | 本地提交（`p5/v3`） |

### P5-V1 偏差与决策

1. **能力声明以实现为准**：`output_formats` 本切片仅声明并协商 `16000/1/s16le`（服务端与客户端双侧拒绝其他格式，`UNSUPPORTED`/`retryable:false`）。24k/48k 随重采样切片与服务端窗 sinc 出口同提交扩容 `docs/20` §能力声明口径的完整表，不虚报。
2. **`tts.end`/`tts.cancel` 控制面消息本切片显式拒绝**（`UNSUPPORTED: … later P5 slice`）；TS 客户端 `end()` 与 Mock 契约对齐（关闭事件流），`cancel()` 走本地停止派发+子进程回收。docs/20 消息表的完整 drain/upstream-abort 语义属后续工单；段状态位（`segment_started_`、`SessionState` 全五态 + CLOSED）与事件发射点（`emit()`/`run_segment()` 终态分支、sink 非零返回 -15 通路）已为其预留。
3. **单段纪律**：首段完成/在途后再次 `speak` 返回 `UNSUPPORTED`（段队列属后续切片）；`revision` 窗口校验预留（本切片仅校验 `revision>=1`/非空/标签拦截）。
4. **数据面无丢失实现**：服务写环前检查 `write_pos-read_pos<capacity`，满则 1 ms 轮询暂停（检查停止位可中断）并计 `ring_backpressure_count`，绝不覆盖未读槽（ctest 断言 `dropped()==0` 且逐帧字节有序完整）；`read_pos` 仅由 TS 客户端推进。
5. **Mock 唯一语义修正落点**：`mock-tts.ts` 仅将无条件 `segment_done` push 包进 `if (s.final)`；迟到旧 epoch 注入（验证 fencing，非终态唯一）保持无条件，与 issue-55 §Mock 对齐口径一致。既有 `con-001/con-007/fault-injection` 均传 `final:true`，零 re-pin。
6. **`voice.rate!==1.0` 客户端侧 `UNSUPPORTED`**（DEC-P5-001 口径）；`[01]/[02]/[03]` 声线标签双侧拦截（TS 正则 reject `INVALID_ARGUMENT`，服务兜底同样拒绝）。
7. **`DIIS_BUILD_LTVOX_TTS=ON` 本切片行为**：完成 `LTVOX_UPSTREAM_DIR`（cache 变量或环境变量）+ pin `811d669b07eebcf96c9ad2b72fa022823eeef1c5` + `models/u16`/`speech16.lex` + `main/engine/` 干净的 CMake 强校验后仍只构建 Fake 骨架（`--engine ltvox` 运行期给出可操作拒启信息），LtVoxEngine TU 由真引擎工单落地；开关 ON 且无 `LTVOX_UPSTREAM_DIR` 时 configure FATAL_ERROR（工单 Acceptance 第 8 条）。本条记录的「只建 Fake」状态自 P5-V5（#60）起失效：ON 构建现在编译真引擎并接入 `--engine ltvox`。

### P5-V2 偏差与决策

1. **本切片边界 = 提交窗，不是事件流终态**：`tts.end` 只做「关闭提交窗 + `tts.end_ack {status:"draining"}` + 幂等」，已接受队列继续合成并按 revision 收尾；`tts.ended` 派发、事件流终态与 `tts.cancel`（session 级 `CANCELLED`、`-15` 二义分诊）整体归 #58。服务端已预留 `session_cancelled_` 内部标志与 `terminating()` 闸门，`tts.cancel` 仍显式 `UNSUPPORTED`，不伪装支持；TS 侧 `end()` 因此仍在 ack 后关闭本地事件流（与 P2 Mock 契约一致），Mock 的 `end()` 则按文档语义排空已接受队列后关流（P2 冻结件 `con-001` 依赖 `speak→end→drain` 能拿到 `audio→segment_done`）。
2. **revision 窗口的判定权威在服务端**：段冻结点 = 该 `segment_id` 第一次把块写入 ring 且排队 `tts.audio_ready` 的临界区（写槽、置 `audio_emitted`、发事件同锁完成），保证「已写环」与「已发 audio」不可能出现中间态；TS 客户端另持一份本地 revision 镜像（`revision/audioEmitted/done`）用于把 `speak()` 直接 reject 在 Promise 上，服务端仍是最终裁决者（客户端尚未收到 audio 时服务端可能已提交，行为一致且拒绝码相同）。
3. **替换只丢属于自己的 attempt 栅栏**：`GENERATING→GENERATING` 的段内中止只在 `active_attempt_id_` 等于该段当前 attempt 时清栅栏，因此不同 `segment_id` 的排队替换绝不抢占在途段（ctest 断言 `synthesis_abort_attempt_count=0` 且 holder 仍自有 `segment_done`；栅栏被误清的旧实现会被该断言抓住）。已离开 `synthesize` 但尚未走到终态的窗口也一并封住：栅栏清零后终态事件同样不会提交。
4. **`attempt_id` 由服务端分配、客户端可预置**：docs/20 §tts.speak 把 `attempt_id` 列为可选字段（客户端生成或递增）。实现按此口径——客户端每次 `speak` 带递增 `attempt_id`，服务端校验严格递增（同号/倒退 `INVALID_ARGUMENT`），缺省时服务端自己 +1；中止令牌与 `tts.stats.active_attempt_id` 都以该单调 id 为准。
5. **`tts.stats` 新增 `end_count`/`queued_segment_count`**：两者是本切片可观测行为（提交窗幂等、队列深度）的证据入口，已同步补进 `docs/20` §诊断指标计数器清单；其余超时/取消类计数器仍由 #58/#59 随功能一起落地，不留空壳字段。
6. **三声线白名单只在 LtVox 侧强制**：`voice_id` 不在 `ltvox-01/02/03` → 客户端在 spawn 之前、服务端在 `tts.open` 均拒绝（`UNSUPPORTED`/`retryable:false`，与 rate/语言/格式同族）；`voice_number()` 保留「未知回落 1」的纯映射语义不动，拒绝上移到 open 层。P2 通用 `MockTtsProvider` 不引入该白名单（`tests/contract/_helpers.ts` 的 `TTS_OPEN.voice_id="v"` 是 P2 冻结夹具，改它等于 re-pin `con-001/con-007/fault-injection`），因此共享契约套件的参数校验只覆盖两侧都成立的规则：空文本、空 `segment_id`、非整数 revision、声线标签正则、`rate!=1.0`；白名单与语言的拒绝在真实路径测试 + ctest 里断言。
7. **Mock 的 revision 下界保持 0**：同上一条，`con-001/con-007` 传的是 `revision: 0`，所以 Mock 只强制「同段 revision 严格递增 + 已发 audio 即冻结」，不强制 `>=1`；`revision >= 1` 由真实客户端与服务端断言（docs/20 §revision 校验）。共享契约用例统一用 `>=1`，两路径口径不冲突。
8. **段队列测试的确定性做法**：真实子进程侧不靠 sleep——用 `ringCapacity=4`/满环停写让 holder 卡在写环，再一次性提交 `draft rev1` 与 `draft rev2`，「未提交」窗口成为可控状态；Mock 侧以「同一 tick 内入队、worker 每轮只处理一段」复现同一窗口；服务端另用可控引擎（GateEngine 停在首次 Sink 回调之前、SilentEngine 零 PCM 完成）把在途中止、零提交终态补漏这两条无法用真实引擎时序稳定复现的分支钉死。Fake 引擎结果一律标 E3，不作任何音质/延迟（E4）结论。
9. **`tts_tests.cpp` 属 session 层测试面**：本切片改 `TtsSession` 语义必须同步改该文件（V1 的 `second_speak_is_unsupported_until_queue_slice` 记录的是「队列未实现」这条已被取代的限制，予以删除并替换为排队/替换/中止/提交窗/白名单五组新断言）；与 #60 的真引擎测试若同文件相撞，按「各留各的 TEST」解决，无共享 helper 语义冲突。

### P5-V3 偏差与决策

1. **`-15` 三态判定收在单一临界区**：桥接不在 Sink 回调里「猜」是谁让它返回非零，而是只在 `synthesize` 返回后、`run_segment` 持 `mutex_` 的那一刻按 `session_cancelled_||stop_` → 段内 `attempt_id` 栅栏失效 → 其余非零码的顺序判一次（docs/20 §取消与 `-15` 三态判定单点）。取消标志与栅栏只有「置位」方向，故竞态双方谁先被观察到就永久拥有终态，另一条路径降级为幂等操作——这是三场景行为可确定的根因，也是 `sink_fault_count` 只在第三分支增计的原因（取消与 revision 中止的 `-15` 恒不计为故障）。
2. **`cancel()` 只走冻结图的一条边**：仅 `GENERATING → CANCELLED` 是状态机迁移；`IDLE`/`COMPLETE` 下的 `cancel()` 按 docs/20 表取「会话关闭」分支（记 `CLOSED`，不发任何事件、拒绝后续 `speak`），`CANCELLED`/`FAILED` 下重复 `cancel()` 纯幂等（`cancel_count` 不重复计数）。这样 `docs/05` 的五态图与 `con-006` 表校验零改动。
3. **`close()` 不覆写已记录的终态**：`close()` 仍把 `IDLE`/`GENERATING`/`COMPLETE` 记为会话级 `CLOSED`（docs/20 §诊断指标口径不变），但已存在的 `CANCELLED`/`FAILED` 保留，`tts.stats.state` 继续报告会话为何结束——否则「终态唯一」的证据在回收后不可读（V2 既有断言 COMPLETE→`CLOSED` 不受影响）。
4. **`tts.ended` 由服务端排空后异步下发**：V2 的「ack 即关闭本地流」临时口径已按 docs/20 §tts.end 收敛——服务端在提交窗关闭且队列排空（含在途 attempt 结束）后发且仅发一次 `tts.ended`，客户端 `end()` 的 Promise 在该帧到达（或会话已终态：terminal error / cancel / 断连）时 resolve；`attempt_running_` 只在 worker 全程持有，杜绝 `tts.ended` 插在最后一块 `audio` 与其 `segment_done` 之间。`CANCELLED`/`FAILED` 会话永不被补发 `tts.ended`（幂等忽略，不排空终态会话）。
5. **`tts.ended` 是控制面帧，不是 `TtsEvent`**：`schemas/diis-v0.3.schema.ts:133-136` 的 `TtsEvent` 三分支与五个冻结 JSON Schema 零改动（ADR-020 决策 7/承诺），终止帧只在 `src/tts/protocol.ts` 的 `TTS_EVENT_TYPES` 内被消费并关闭本地事件流。
6. **注入触发点沿用 docs/20 冻结名并新增停驻名**：`--fault-sink-error-after-chunks N`（非取消 `-15`）沿用 §故障注入参数冻结清单，`N=0` 定为「首个已提交输出块之后」（= 5 次 200 样本回调），避免真实块数与引擎回调数歧义；新增 `--fault-sink-hold-at-callback N` + `--fault-sink-hold-ms M` 把注入点变成可停驻窗口（不与故障联用时是纯竞态窗口），使「`-15` 在取消之前/之后返回」两种交错可被强制而非计时（每个新名字都配行为测试，CODING_STANDARDS 第 5 条）。ctest 另用 `FakeTtsEngine::waitSinkFaultParked()/releaseSinkFault()` 做无超时的强制交错；`--fault-sink-hold-at-callback 0` 单独使用还钉住了「在途但零提交」窗口，使 revision 中止的 `-15` 分支能在真实子进程上断言（`TEST-TTS-005 真实：在途 revision 中止复用同一个 -15 却不进 CANCELLED`）。
7. **TS 侧 cancel 的顺序即语义**：`#dead`（停止派发）与 `#queue.abort()`（丢弃未消费队列）在任何 `await` 之前同步完成，`tts.cancel` 只作尽力发送（1 s 超时且吞掉异常），随后统一走 `#teardown()` 回收子进程与 0700 临时目录；`cancel()`/`close()` 各记忆自己的 Promise，故重复 `cancel`、`cancel` 后 `close`、`AbortSignal` 二次触发都不抛也不产生第二次副作用（docs/20 §生命周期回收）。
8. **AbortSignal 断言只在真实路径跑**：P2 冻结的 `MockTtsProvider` 从不消费 `OpenOptions.signal`（Mock 无连接可留），故「abort 等价 cancel」这条共享形状注册在真实客户端一侧并在测试名与注释里标明，不改 Mock 以守住 ADR-020「Mock 仅一处语义修正」的承诺。
9. **量化「零后续」用静默窗口而非事件**：断言缺失事件没有可 await 的信号，故 contract/ctest 一律用「在注入停驻窗口已过后的固定静默窗内帧数不再增长」作 oracle，并在窗口处注明原因（ts-no-test-timers 规则的集成测试例外）；交错本身由注入点停驻保证确定，而非依赖 sleep 猜时序。
10. **Fake 引擎结果一律标 E3**：本切片所有首块/取消/故障数字都来自 `FakeTtsEngine` 沙箱，不作任何音质、延迟或目标机（E4）结论；`TEST-TTS-005` 的环境本就是 CI/开发机（`docs/11`），故判 PASS 仅到 E3 口径，`EV-TTS-*` 记录与 `docs/13` 台账行仍随 #68 P5-V13 统一回填。

### P5-V5 偏差与决策

1. **`engine.h` 最小增补**：新增 `make_ltvox_engine()` 工厂声明（+`<memory>` include）。`service.cpp::make_engine` 的 `#ifdef DIIS_TTS_HAS_LTVOX` 接缝按文件所有权由 #57 的 V2 提交落地（与 ImplP5V2 核对确认字节级形状后，本切片 E4 运行时临时应用、验证后已还原——本分支不触碰 `service.cpp`；#57 合入后 ON 构建自动接通）。
2. **便携编译配置核实**：上游 `core/voice16.h` 无条件引用 `affine4`，而它只在 `core/quad32.inc` 中定义、且仅 `CH8_C3_TILES` 门控 include——故除工单点名的 `CH8_RING`+`CH8_DMA_FRAMES=1` 外必须带 `CH8_C3_TILES`；与 ESP32-C3 指令/私有布局绑定的 `CH8_C3_NORM/DOT/PACK/STAGED/FLOW/WIDE` 一律不定义（`net32.inc` 含 `mulhsu` 内联汇编、`pair16.inc` 含固件符号 asm 引用，均在对应门下），实测该最小集即可编出 live8/stream8/text8 且链接期未定义符号仅 `ch8_speaker01..03`（无其他固件符号需要桥接，arena 由 `ch8_voice_bytes()` 工作区覆盖）。
3. **`esp_timer.h` shim 按工单交付**：`ltvox_host_shim/esp_timer.h` + bridge TU 内 `esp_timer_get_time()`（steady_clock 微秒）。最小配置（无 `CH8_C3_STAGED`）实际不引用它，保留以满足上游条件分支的主机可移植性并为后续开关组合留路。
4. **`ch8_speaker01..03` 定义为非 const `alignas(16)` 数组**（各 12,784 B，启动一次性写满；上游以 `extern "C" const` 视图引用——write-once-then-read 惯例，避免对 const 定义做非常规写入）。
5. **init 拒启口径强于「文件存在」**：magic/尺寸校验之外，直接实例化上游 `AcousticModel::load`（对三个声线表逐一）与 `VocModel::load` 做全量结构校验，lexicon 另按 `text8.cpp` 口径校验 `CH8LEX01` + offset 8 自描述尺寸；任一失败 `init=false` → 服务非零退出（不留运行期 `-14` 竞态）。
6. **工作区**：`ch8_voice_bytes()` 实测 94,624 B，`posix_memalign(16)` 一次性分配并在 init 打印字节数（spec §线程与资源）；scratch/plan/arena 复用同一缓冲，与上游 `ch8_say_utf8` 的原地布局约束一致。
7. **上游零写入纪律**：CMake/ctest 侧所有 git 调用清空 `GIT_*` 环境并设 `GIT_OPTIONAL_LOCKS=0`。教训实录：首版 reject-test 在 pre-commit hook 环境（导出 `GIT_DIR`/`GIT_INDEX_FILE`）下运行时，fixture 的 `git init/add/commit` 被重定向到 DIIS 仓库，产出一条名为 `fixture` 的误提交；当场清理（`git reset` 回基点，工作树无损，孤儿对象不入历史），并以 `GIT_DIR=$PWD/.git ctest` 场景回归验证隔离修复。构建前后上游 `git status` 快照逐字节一致（EV-TTS-001）。
8. **新建 `tests/contract/tts-ltvox-service.test.ts` 为新增文件**，不改动 #57 拥有的既有 `tts-*` 契约资产；CI 默认 SKIP（`DIIS_LTVOX_TTS_TEST=1` opt-in，仿 sherpa 先例），头注声明不宣告 TEST-TTS-* 正式 PASS。
9. **evidence 未新增 schema**：`evidence/tts/raw/ltvox-three-voices.json` 沿用 evidence/asr 的「文本 JSON + md 记录」先例，`validate.py` 对该域无 schema 强制；二进制 PCM 由根 `.gitignore`（`*.pcm`）排除。

### P5-V6 偏差与决策

1. **重采样落点为独立 TU、会话层单点挂钩**：新增 `native/services/tts-ltvox/resampler.{h,cpp}`（仿 ASR `resampler.*` 先例，纯 DSP 无会话依赖，可独立单测）；`session.cpp` 只在 PCM 进 ring 前加一步 `resampler_.process()`（`on_pcm`）、流末 `finish()` 冲刷尾窗（`run_segment`）与 per-stream `reset()`，`chunk_index`/960 样本块切分与 `tts.audio_ready` 发射逻辑未动。`connection.cpp` 的 `tts.open` 未改（`UNSUPPORTED` 拒绝路径本就存在，扩容由 `session.open` 承担）。
2. **零状态跨调用连续 = 跨调用相位游标 + 输入滑窗**（非全局静态）：分块策略文档化于 `resampler.h` 头注与 docs/20 §重采样归属服务引擎出口——任一输出样本只由其完整 48 抽头输入窗口决定，窗口未齐不早发（`finish()` 才做流末零延拓），故任意分块（200 样本回调、7 样本碎块、整段）逐字节一致；ctest 与契约测试各断言一次。
3. **块尾语义**：`finish()` 冲刷出的尾窗样本并入 `pending_` 后按同一 while 规则切 960 满块 + 实际长度尾块，规避「冲刷后残余 >960」的单块超规；非 16k 出口下 200 样本输入粒度与 960 输出块互不整除的对齐规则（偶数字节、s16le 样本边界、`start_sample`/`end_sample` 按输出样本连续计数）写入 docs/20 §输入粒度与输出块对齐并各有测试（issue-61 Acceptance 第 4 条）。
4. **`TtsControlError` 增加 `readonly retryable = false`**（`src/tts/protocol.ts` 一处字段新增，无签名改动）：控制面拒绝按 docs/03 §错误语义一律不可重试，使 open 协商拒绝的 `retryable:false` 口径可断言；与 #57 的会话/队列资产无交集。
5. **既有 capabilities 深比对同步**：`tests/contract/tts-real-service.test.ts` 与 `tts-ltvox-service.test.ts` 各只改 `EXPECTED_CAPABILITIES.output_formats` 一处（本切片直接使能的断言），`tts-conformance.ts`（#57 所有）零改动；新断言全部落在新文件 `tts-resample.test.ts`。
6. **时长口径**：内部 ≤0.5% 目标对任意 ≥10 ms 引擎流成立（绝对误差恒 <1 输出样本）；`resampler_duration_error_within_half_percent_on_short_streams` 对 1 样本极端流只断言绝对界，相对界从 160 样本（10 ms）起断言。E3 沙箱数值不冒充 `TEST-TTS-006`（E4 硬线 ≤1% 属目标机）。

### P5-V7 偏差与决策

1. **前沿/账本计数落点**：P3 无「已提交/已消费前沿」接口（笔记 20 §3 已证），计数全部落在新 TU `core/playback_driver.*`（`BackpressureSubmitter::submitted_samples()`、`PlaybackSinkCore::output_samples()/discarded_stale_frames()`、`FrontierMonitor` 采样违例），sink 仅为 PW 薄层；P3 三个冻结类零改动（`git diff` 佐证）。
2. **零填三分级（如实而非掩盖）**：实测该 ALSA Sink quanta ≈240 ms（16–17 个 `on_process` 周期/4.1 s），`PW_DIRECTION_OUTPUT` 流激活后首个周期一次性索取整队缓冲——远超任何 prime 值，其补零记 `startup_zero_frames`；EOS（生产者交接完成时刻精确打点）之后的收尾补零记 `tail_zero_frames`；仅播放进行中的断供记 `underrun_frames`。TEST-TTS-002 快合成 `underrun=0` 硬线据此才有可测意义（#63-65 沿用同一计数）。
3. **水位门控为提交器而非环**：逻辑水位 200 < 物理环 256 由 `kPlaybackWaterlineFrames` 常量断言护栏；满水位时 `submit_frame` 返回 `TimedOut` 交给生产者重试（harness 100→20 ms 预算循环），任何路径不 `push` 满环，`dropped()` 增量恒 0 由 CI 与目标机双侧断言。
4. **`explicit_stop` 边界执行**：harness 默认 EOF 只排空不终结；`--explicit-stop-on-eof`（及 abort 信号路径）才调 `explicit_stop()`，随后如实记录 `stop_accepted_ns`、`staged_at_stop`、`emitted_after_stop`（真机 193/193——停止被接受后暂存帧仍物理播出），统计恒 `physical_silence_claimed:false`。段间切换仅递增 `playback_generation`（switch 场景真机 99 帧旧代零输出）。
5. **重采样复用方式**：16k→48k 直接以源文件编译 `native/services/tts-ltvox/resampler.cpp` 进 harness 目标（该 TU 零外部依赖），不链接 `diis_tts_core`（避免把 `DIIS_BUILD_MODEL_SERVICES` 门与 PIPEWIRE 门耦进 audio-worker，也零改动 #61 资产）；24k→48k harness 侧确定性整数 x2 线性插值（文档化为验收工具路径，非服务出口；正式 006 判据走服务 48k 出口）。
6. **WirePlumber 策略勘误（目标机事实）**：PipeWire 1.6.4 + WirePlumber 0.5.14 实测对 Playback 与 Record 流覆盖全部三种显式目标机制（`target.object` 属性、`node.target` 旧属性、`pw_stream_connect(remote_node=节点id)`，`pw-play --target`/`pw-record --target` 同样被重路由——后者回落默认 Source 即麦克风）。sink 仍按文档契约绑定（合规图生效、无硬编码数字 ID，运行时按 `node.name` 注册表解析）；自测脚本对**仅自建流端口** `pw-link` 重连完成定向内容验证，默认路由与持久配置零改动。#63-65 若需把 E4 流钉到非默认设备须沿用重连手法。
7. **内容判定的声道坑（教训实录）**：对交织 stereo 整串跑单频 Goertzel 会把一切频率减半（L,R 复制等效 2× 上采样），首版判定全错；`tts_playback_verify.py` 改为单声道抽取后 null-sink 内容判定 182.2× 主峰一次通过。
8. **物理可闻复核受限如实披露**：默认 Sink 用户音量 ~2% 为既有用户设置，本切片不改写；物理链路出声以 `wpctl` 期间快照（流已 link 到 node 60 playback 端口且 `[active]`）、实时节奏消费与账本机器可证口径记录，人耳听测复核随 #63-65 正式 E4（或用户调高音量后复跑 `npm run test:tts:playback:target`）。

### P5-V11 偏差与决策

1. **离线评估口径与 TEST ID 隔离**：本切片全部产物（跑批、CER、RTF、盲包）按 docs/21 §合成参数矩阵标注 `rtf_mode=offline`，不挂 `TEST-TTS-001..007` 任何判据、不产出实时首包数字；LtVox 单句 `synth_ms` 为整句墙钟（含每进程一次引擎 init，自检 CLI 接缝使然），只作离线 RTF 统计口径。首包/流式正式判定仍归 #63/#64/#65。
2. **LtVox 合成走已验收接缝而非新建二进制**：文件所有权禁改 `native/services/tts-ltvox/` 与 `src/tts/`，跑批采用 EV-TTS-001/#60 已验收的 `diis-ltvox-selfcheck --text/--voice/--style` CLI 面，每句一进程（实测 360 句总墙钟 15 s，无并发，符合 docs/21 §运行隔离的串行要求）；服务/TS 客户端链路留作实时 E4 切片，不在此重复建桥。
3. **style 0/2/3 全量扫描与 24k/48k 参数矩阵不在本切片**：工单 #66 的 What-to-build 提到参数矩阵，但本切片验收（任务说明逐条化后）只要求「三声线 ×（主测 style=1）× 16k/mono/s16le」；24k/48k 引擎出口由 #61（V6）落在服务重采样层、其音质矩阵属后续，未在此预跑。此口径差异如实记录，避免「矩阵已测」的误读。
4. **`num` 子集汉字书写含 `〇`→`零` 统一**：初稿电话号码/年份用 `〇`（U+3007），其对 LtVox 词表读取与归一化收益均不确定，且 `零` 为汉字数字的无歧义写法，冻结前统一替换并重算清单 sha256（`selection.notes` 未记，因替换发生在定稿前、非删减）。
5. **MeloTTS 规则 FST 未启用**：`date.fst/number.fst/phone.fst` 仅在输入含阿拉伯数字时起作用；冻结清单通篇无阿拉伯数字（单测断言），启用与否恒等，故 `OfflineTts` 配置不带 `rule_fsts`，批清单 `notes` 记录该决定。`num_threads=1`（docs/21 建议值）并在报告披露。
6. **OOV 预检在定稿前执行并双落点**：mix 子集按 lexicon 覆盖选词（`PipeWire`、`ONNX`、`API`、`config` 等 OOV 词全部避开；被排除的词从未进入冻结清单，故 `selection.notes` 记「替换记录」为无 OOV + 预检 JSON 指路 `melotts-oov-check.json`）；预检脚本化（`tts-eval-melotts-batch.py` 阶段 2）在每次跑批前强制复验，OOV≠0 即拒跑，防止清单与词表漂移后静默失配。
7. **裁判 CER 的汉字数字口径**：参考文本按 docs/21 用汉字字面而 `bilingual-zh-en-int8` 转写输出阿拉伯数字，`digits="keep"`（docs/21 明令禁启 hanzi 转换）下 num 子集 CER 被系统性抬高（LtVox≈0.07–0.10 均值仍最低、MeloTTS≈0.19），此为裁判底噪的一部分；报告与 `cer-summary.json.disclaimer` 均披露「仅作同集相对比较」，`num` 列不做候选间字面解读。
8. **盲包映射表与答题表的入库边界**：映射表（盲码→候选/文本）留在持久盘 `<EVAL_ROOT>/blind/mapping.json`（清单只记其 sha256 与路径占位符），仓库内 `blind-answer-sheet.md` 仅含盲码——评分结束前仓内材料不泄露候选身份；EV 证据编号与 docs/13 台账行留待 #67 人工评分收口时统一登记（docs/21 §测试到证据的映射「规格阶段不预造编号」）。
9. **新增两个 `evidence/tts/` 证据 Schema 而非动 `schemas/`**：`tts-corpus-manifest.schema.json` 与 `tts-batch-manifest.schema.json` 按 AGENTS.md 证据 Schema 位置约定放证据域（对照 `evidence/audio/hotplug-evidence.schema.json` 先例），五个冻结 schema 与 `validate.py` 的 schema 集合零改动；批清单 schema 用 `rtf_mode: const offline` 把「本域数字不得冒充实时口径」写死进结构。`validate.py` 未新增 tts 规则（非本工单所有权），等价校验落在 `eval:tts:verify` 与单测双道。
10. **证据路径脱敏**：入库 JSON 一律以 `<EVAL_ROOT>/<UPSTREAM_DIR>/<MELO_MODEL_DIR>/<XDG_DATA_HOME>/<ASR_MODEL_DIR>` 占位符记录路径，运行期真实路径只出现在持久盘；`no-hardcoded-user-home-paths` 规则实测通过。
