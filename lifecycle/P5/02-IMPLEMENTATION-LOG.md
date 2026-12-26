# P5 TTS Provider — Implementation Log

> 文档版本 0.3.1 ｜ 状态：In Review（13 切片执行完毕，待 P5 独立门禁签字） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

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
| 相关 Commit | 见下方「切片索引」（P5-V1..V13 合并链 `3955877`..`fdca642` + 评审修复 A `f33ff45`/B `ec26ddb`；#68 收尾提交见本分支） |

## 记录

P5 十三切片全部执行完毕并本地合入集成分支 `p5/tts-provider`（不 push；远端动作由负责人裁决）。V1–V4/V6 为 E3 可移植内核，V5/V7–V10 为真引擎与目标机 E4，V11/V12 为离线评估与人工盲听收口；`main...HEAD` 经两轴评审（Standards/Spec）后由评审修复 A（代码/契约/文档轴）与 B（E4 证据真实性轴）收口，#68 在合并后 tip 做全量回归与门禁材料。

### 切片索引（13 工单 + 两轴评审修复）

| 切片 | 工单 | 内容 | 合入（merge commit） | 状态 |
|---|---|---|---|---|
| P5-V1 | #56 | TTS 服务骨架、Fake 引擎、单段流式 PCM 闭环 | `3955877` | ✅ 已合入 |
| P5-V2 | #57 | 段队列、revision/final 语义、参数校验（TEST-TTS-003 E3） | `60003e6` | ✅ 已合入 |
| P5-V3 | #58 | 取消/结束/关闭与 `-15` 三态（TEST-TTS-005 E3） | `9c1d8e6` | ✅ 已合入 |
| P5-V4 | #59 | 超时看门狗、负码映射、崩溃韧性 | `39861ad` | ✅ 已合入 |
| P5-V5 | #60 | LtVox 上游桥接、真引擎三声线、拒启校验（EV-TTS-001） | `bf832be` | ✅ 已合入 |
| P5-V6 | #61 | 服务出口重采样与 16k/24k/48k 协商 | `d3a577c` | ✅ 已合入 |
| P5-V7 | #62 | PipeWire 输出消费者与背压/generation 底座（EV-TTS-002） | `b7d7330` | ✅ 已合入 |
| P5-V8 | #63 | E4 正式跑分 TEST-TTS-001/006（EV-TTS-003/004；阈值冻结 DEC-P5-007） | `ac7d6ae` | ✅ 已合入 |
| P5-V9 | #64 | E4 正式跑分 TEST-TTS-002/004（EV-TTS-005/006；含证据数字对齐修正 `f1773aa`） | `f60b2c1` | ✅ 已合入 |
| P5-V10 | #65 | E4 正式跑分 TEST-TTS-007 双实例切换（EV-TTS-007） | `97b0a18` | ✅ 已合入 |
| P5-V11 | #66 | 音质离线评估工具链、冻结语料、盲包备料（EV-TTS-008 前身材料） | `0b724f3` | ✅ 已合入 |
| P5-V12 | #67 | 盲听评分工具（`a273123`）+ 评分回收/音质报告定稿/OQ-12 TTS 侧选型（EV-TTS-008、DEC-P5-010） | `a273123`、`fdca642` | ✅ 已合入 |
| P5-V13 | #68 | 全量回归、EV 引用回填（EV-TTS-009/010）、`00-04` 收口、`05` 送签稿与 `06` 交接 | 本分支提交（基于 `fdca642`） | 🟡 材料完成，**Pending 送签** |
| 评审修复 A | — | Standards/Spec 两轴代码/契约/文档项收口（详见下文「评审修复 A」节） | `f33ff45` | ✅ 已合入 |
| 评审修复 B | — | E4 证据轴：007 写出时钟度量/001 必含列/矩阵补跑/工具链可移植（详见下文 B 节） | `ec26ddb` | ✅ 已合入 |

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | P5-V1 TTS 服务骨架、Fake 引擎与单段流式 PCM 闭环（#56） | `native/services/tts-ltvox/`、`src/tts/`、`tests/contract/tts-*.ts`、`examples/tts-demo.ts`、`scripts/demo/tts-e2e.sh`、`package.json`、`native/CMakeLists.txt` | 纵向切片打通 spawn→握手→tts.open/tts.ring→单段 tts.speak→audio_ready/segment_done→memfd PCM 消费→close 回收全链路；`DIIS_BUILD_LTVOX_TTS` 默认 OFF，Fake 引擎 CI 零上游依赖 | ctest `diis_tts_tests` 13 例；`tests/contract` 全套 71 pass/3 skip，Mock 与真实子进程共用 `tts-conformance.ts` 同一套断言（E3）；`npm run demo:tts` 可用；`npm run check` TOTAL_FAIL 0 | 7c78679 |
| 2026-12-26 | P5-V2 段队列、revision/final 语义与参数校验（#57） | `native/services/tts-ltvox/{session.h,session.cpp,connection.cpp}`、`src/tts/provider.ts`、`src/testing/mocks/mock-tts.ts`、`tests/contract/tts-{conformance,session-lifecycle,real-service}.test.ts`、`native/services/tts-ltvox/tests/tts_tests.cpp`、`docs/20-TTS-PROVIDER-DESIGN.md` | 服务端单 worker FIFO 段队列 + 全量快照 revision 窗口（未提交可替换、在途走内部 `attempt_id` 中止令牌、已发 audio 后拒绝）+ `tts.end` 提交窗 + open/speak 边界参数校验（三声线白名单、语言、格式、空文本、声线标签）；Mock 同步实现同一套段队列/revision 语义 | ctest `diis_tts_tests` 29 例（含满环停写下的 queued 替换、GateEngine 在途中止零提交、attempt_id 单调）；`tests/contract` 全套 104 例中 98 pass/6 skip，TEST-TTS-003（E3）断言在 Mock 与真实子进程双路径同套通过；`npm run check` TOTAL_FAIL 0；本切片只做 submit-window，事件流终态与 `tts.ended`/`tts.cancel` 归 #58 | 03305e1（docs 回填 b5023ab；补测断言随后一提交，均已合入 `p5/v2`） |
| 2026-12-26 | P5-V5 LtVox 上游桥接移植、真引擎三声线合成与模型加载拒启校验（#60） | `native/services/tts-ltvox/`（`ltvox_bridge.*`、`ltvox_engine.*`、`ltvox_host_shim/esp_timer.h`、`ltvox_upstream.cmake`、`selfcheck/`、`CMakeLists.txt`、`main.cpp`、`engine.h` 增 `make_ltvox_engine()` 声明）、`native/CMakeLists.txt`（`DIIS_BUILD_LTVOX_SELFCHECK`）、`tests/contract/tts-ltvox-service.test.ts`（新建 opt-in）、`package.json`（`test:ltvox:target`）、`evidence/tts/`、`docs/13` | DIIS 自写 CMake 只读编译上游 pin `811d669`（Apache-2.0）`main/engine/` 最小源集（live8/stream8/text8 + `CH8_RING`/`CH8_DMA_FRAMES=1`/便携 `CH8_C3_TILES`），桥接 TU 定义 `ch8_speaker01..03` 并加载校验全部 blob（magic/尺寸/引擎 loader 全量校验、`/tmp` 与 `/var/tmp` 拒启、无权重硬编码路径），`LtVoxEngine : ITtsEngine` 先 `ch8_voice_select` 再 `ch8_say_utf8` 经 Sink 逐 200 样本出 16k mono s16le，`ch8_voice_bytes()=94,624 B` 启动打印 | ctest `diis_tts_ltvox_reject_tests`（无 .git / 非 pin HEAD / engine dirty 三例拒配 + 阳性对照）在 OFF/ON 两种构建均 100% passed；`diis-ltvox-selfcheck` 三声线 rc=0 非零 PCM（82,200/82,800/92,800 样本）；service+真实客户端三声线 E4（EV-TTS-001，含恰一次 `segment_done`、零 error、模型缺失/坏 magic/`/tmp` 三类拒启 exit 2）；默认构建 `npm run check` TOTAL_FAIL 0、契约全套 77 项 71 pass/6 skip | a26542c |

| 2026-12-26 | P5-V6 服务出口重采样与 16k/24k/48k 格式协商（#61） | `native/services/tts-ltvox/`（新建 `resampler.*`、`tests/resampler_tests.cpp`；`session.*` 出口挂钩与协商集扩容、`CMakeLists.txt` 增 TU）、`src/tts/`（`provider.ts` 协商集、`protocol.ts` `TtsControlError.retryable`）、`tests/contract/tts-resample.test.ts`（新建）、`tests/contract/tts-real-service.test.ts`、`tests/contract/tts-ltvox-service.test.ts`（capabilities 期望同步）、`docs/20` §数据面与格式转换 | 引擎出口确定性窗 sinc 多相插值（16k 位精确直通；24k ×3/2、48k ×3，整数 L/M 相位抽头表、跨调用相位游标，分块喂入逐字节不变；边界零延拓，总样本数 `ceil(N·L/M)`）；协商集双侧扩容并对非集内格式（`f32le`/2ch/32000/44100 等）在 spawn 前拒 `UNSUPPORTED`（`retryable:false`、无 post-open error）；出口块默认 960 输出样本/块，尾块实际长度，`chunk_index` 递增；TS 客户端零信号处理原样透传 | ctest `diis_tts_tests` 22 例全绿（含重采样正弦主频/幅度/镜像/时长/确定性单测与 48k 会话级环级断言）；`tests/contract` 全套 81 pass/0 fail/6 skip（新增 `tts-resample.test.ts` 10 例：合法格式逐 chunk `AudioFormat` 一致 + 字节数核对、200 样本粒度对齐、16k ramp 逐样本透传、两次运行逐字节一致、wire 头协商率对账）；E3 口径，不产出 E4/TEST-TTS-006 数字 | 本分支 `p5/v6` |
| 2026-12-26 | P5-V11 中文 TTS 音质与第二候选离线评估工具链、自动跑批与盲听包（#66） | `scripts/acceptance/tts-eval-*.py/.sh/.cpp`（新建 9 个评估脚本/工具）、`tests/python/test_tts_corpus.py`（新建）、`evidence/tts/`（`corpus/tts-eval-corpus.json`、`tts-corpus-manifest.schema.json`、`tts-batch-manifest.schema.json`、`raw/ltvox-0{1,2,3}-batch.json`+`ltvox-batch-run-index.json`、`raw/melotts-*.json`、`raw/cer-*.json`、`raw/blind-pack-manifest.json`、`raw/loudnorm-stats.json`、`P5-V11-EVAL-REPORT.md`、`blind-answer-sheet.md`、`README.md`）、`package.json`（`eval:tts:*` 9 个脚本） | 按 docs/21 落地纯自动化评估链：冻结自建 120 条四子集清单（清洗规则+种子 20261226+`corpus_sha256=f490f03b…`，字节级可复现并由单测断言、与 P4 ASR 源文本去重）；LtVox 经已验收 `diis-ltvox-selfcheck` CLI 接缝三声线×120 句串行跑批（16k/mono/s16le WAV 落持久盘 `<EVAL_ROOT>/`，不入库；15 s 跑完 360 条，mean_rtf(offline)≈0.0103–0.0106，权重 pin+SHA-256 记录）；MeloTTS `vits-melo-tts-zh_en`（MIT，159.5 MiB，包/`model.onnx` SHA-256+URL 记录）用 sherpa-onnx 1.13.8 C API `OfflineTts` 离线同集 120/120（num_threads=1、mean_rtf≈0.594、mix 词表 OOV 0/31）；参考 CER 走 P4 已验收 ASR 链（`--pace offline`、复用 `asr_normalize.py`/`asr_metrics.py`、`normalizer_sha256` 与最差 5 条入库，LtVox 均值 0.1153–0.1328 vs MeloTTS 0.2752，仅作相对比较）；响度归一（RMS −20 dBFS/峰值 ≤ −1 dBFS，160 样本仅 1 条软限幅）+ 40 基准文本×4 候选=160 条随机盲序包+映射表（持久盘）+答题表模板，人工 MOS 与 OQ-12 结论留 #67 | 不新增 `TEST-TTS-*` 判据、不挂 E4 名义（离线评估口径）；`npm run check` TOTAL_FAIL 0、ctest 11/11（pre-commit 实测）；音频/权重零入库（git 状态与 `.gitignore` 双证） | 91d0afc |
| 2026-12-26 | P5-V8 目标机 E4 验收 TEST-TTS-001（首包）与 TEST-TTS-006（格式）正式跑分（#63） | `scripts/acceptance/tts-e4-{preflight.sh,001.sh,006.sh,driver.ts,stats.py}`（新建一键 E4 脚本：环境自检/并发与负载快照/路由快照+trap/真引擎驱动/统计判定）、`evidence/tts/EV-TTS-003.md`、`EV-TTS-004.md`、`evidence/tts/raw/p5-v8-e4/`（driver/verdict/冻结/事件与统计 JSON；ledger 与音频产物 ignore）、`.gitignore`（tts E4 逐帧 ledger 不入库行）、`docs/11`+`scripts/_data.py`（001 判据行 Proposed→Frozen 同步）、`tests/acceptance-test-matrix.md`（001/006 回填 PASS）、`docs/13`（EV-TTS-003/004 台账行）、`lifecycle/P5/03/04`（结果行 + DEC-P5-007 冻结记录） | P5 首包与格式 E4 正式判据落分：真引擎全链（LtVox+真实客户端+事件流+harness 物理实播）跑分前一次性冻结阈值（p95≤1.0 s，DEC-P5-005 窗口），N=30 p50=3.3/p95=5.22 ms PASS；24k/48k 协商+重采样+实播时长误差 0.0000%/0.0000% PASS，含引擎确定性探针与无变速/无杂音客观旁证，听测留人工复核位 | `a5502a6` + 本回填提交 |
| 2026-12-26 | P5-V7 PipeWire 输出消费者与背压/generation 播放驱动底座（#62） | `native/audio-worker/`（新建 `core/playback_driver.{h,cpp}`、`core/pipewire_playback_sink.{h,cpp}`、`cli/tts_playback_harness.cpp`、`tests/playback_driver_tests.cpp`、`CMakeLists.txt` 增 TU/测试/harness 目标）、`scripts/acceptance/`（新建 `tts-playback-selftest.sh`、`tts_playback_feed.py`、`tts_playback_verify.py`）、`package.json`（`test:tts:playback:target`）、`evidence/tts/`（EV-TTS-002 与 `raw/p5-v7-playback/`）、`docs/13` | 无 PipeWire 依赖的播放驱动底座：`BackpressureSubmitter` 提交前 `staging.size()<200` 逻辑水位预检（超时轮询+停止信号唤醒，杜绝 drop-oldest 触达，`dropped` 恒 0）；`PlaybackSinkCore` 按驱动原子 `playback_generation` 单调过滤（旧代 pop 即弃计 `discarded_stale_frames`、空环零填、逐帧输出账本、已提交/已消费前沿计数落新 TU）；`explicit_stop()` 仅终结播放会话（Stop Accepted≠Physical Silence 如实记录）；`pipewire_playback_sink`（`DIIS_BUILD_PIPEWIRE_BACKEND` 门控）以 `PW_DIRECTION_OUTPUT`/`Playback`/S16LE/2ch/48k + `pw_stream_set_active` 消费 staging 写真实 Sink；harness stdin 长度前缀 PCM 块（携带 generation）→ 16k 复用服务出口 `OutputResampler`/24k 确定性 x2/mono→stereo → 960 样本帧 → 提交器 → sink，导出统计 JSON+账本 JSONL；P3 `FrameRing`/`PlaybackController`/`PipeWireDeviceBackend` 零改动仅组合 | ctest `diis_playback_driver_tests` 10 例全绿、`npm run test:native:pipewire` 9/9（P3 既有播放测试零回归）、`npm run check` TOTAL_FAIL 0；目标机自测 PASS（EV-TTS-002）：物理默认 Sink 实时出声链路（`wpctl` 期间快照 `> SN6140 Analog:playback_*`，~240 ms 大 quanta 16–17 周期/4.1 s）、自建 null-sink monitor 内容判定 440 Hz 主峰 182.2×离带基线/RMS 0.266、快合成 `peak_staged=200` 且 `ring_dropped=0`、真机 A→B 切换 stale 99 帧零输出、终结停止 193 帧停止后排空如实记录、默认路由不变、自建节点残留 0 | 433b7aa |
| 2026-12-26 | P5-V3 session 取消/结束/关闭与 `-15` 三态区分（#58） | `native/services/tts-ltvox/{session.h,session.cpp,connection.cpp,service_wire.cpp,engine.h,fake_engine.{h,cpp},main.cpp,tests/tts_tests.cpp}`、`src/tts/provider.ts`、`tests/contract/tts-{conformance,session-lifecycle,real-service}.ts`、`docs/20-TTS-PROVIDER-DESIGN.md`、`lifecycle/P5/03-TEST-REPORT.md`、`docs/11-ACCEPTANCE-TEST-SPECIFICATION.md`、`tests/acceptance-test-matrix.md` | 接通 `cancel()` 全语义（终止标志先置→停派发→`tts.cancel`→回收子进程与临时文件→resolve 后零后续 `TtsEvent`、幂等）、桥接层 `-15` 三态单点裁决（取消标志 / 段内 `attempt_id` 栅栏 / 非取消故障）、`close()` 非 `GENERATING` 幂等会话关闭、`tts.end` 排空后发 `tts.ended` 关闭事件流，并给 `FakeTtsEngine` 增 `--fault-sink-error-after-chunks`/`--fault-sink-hold-at-callback`/`--fault-sink-hold-ms` 注入触发点，交付 TEST-TTS-005 E3 全套量化判据 | `tts.cancel` 不再是 UNSUPPORTED 桩；`tts.stats` 新增 `cancel_count`/`sink_fault_count`；`end()` 的 Promise 改为排空后 resolve（与 P2 Mock 同语义）；已记录的 `CANCELLED`/`FAILED` 终态不再被 `close()` 覆写；契约取消断言 Mock 与真实子进程双路径同套通过 | 本地提交（`p5/v3`） |
| 2026-12-26 | P5-V9 目标机 E4 验收 TEST-TTS-002（缓冲）与 TEST-TTS-004（前沿）正式跑分（#64） | `scripts/acceptance/tts-e4-{002.sh,004.sh}`（新建一键 E4 脚本）、`scripts/acceptance/tts-e4-driver.ts`（增 `--test 002/004`、慢合成受控 pace 转发泵、多段连发队列、frontier-log 接线）、`scripts/acceptance/tts-e4-stats.py`（增 `stats_002`/`stats_004` 判定）、`native/audio-worker/cli/tts_playback_harness.cpp`（增 `--frontier-log` 逐采样导出，既有统计接缝零改动）、`evidence/tts/EV-TTS-005.md`/`EV-TTS-006.md` 与 `raw/p5-v9-e4/`（preflight×2/verdict/driver/stats/事件与前沿采样与逐帧账本 JSONL/路由快照前后对比，全入库无二进制）、`tests/acceptance-test-matrix.md`（002/004 回填 PASS）、`docs/11`（002/004 结果状态+Evidence ID）、`docs/13`（EV-TTS-005/006 台账行）、`lifecycle/P5/03`、`evidence/tts/README.md` | TEST-TTS-002：快合成（自然速度单段 + 4 段背靠背连发）`peak_staged=200`、`dropped=0`、播放期欠载=0 硬线全中；慢合成（转发泵 0.5x 受控 pace，泵侧供应比 2.00 机器复核）`peak_staged=18`、`dropped=0`、欠载 676 帧按 DEC-P5-004 如实记录不设零判。TEST-TTS-004：harness native 接缝 ~5 ms 连续采样 2,518 次导出逐采样 JSONL，已消费≤已提交、单调不减、账本末行不越已 stage 边界，三路复核违例=0；两 verdict 共 36 项 checks 全真；Profile V 治理（快照/trap/残留 0/未碰 60·61·73/无 sudo）随跑落盘 | 测试提交 + 本回填提交 |
| 2026-12-26 | P5-V4 超时看门狗、负码映射与崩溃韧性（#59） | `native/services/tts-ltvox/{session.h,session.cpp,engine.h,fake_engine.{h,cpp},main.cpp,connection.cpp,tests/tts_tests.cpp}`、`tests/contract/tts-real-service.test.ts`、`docs/20-TTS-PROVIDER-DESIGN.md`、`lifecycle/P5/03-TEST-REPORT.md` | 服务会话层落地 docs/05 冻结窗口的**单一可重置看门狗**（进入 `synthesize` 置 3 s 首包 deadline、Sink 回调到达/返回推至 2 s、调用返回即取消，尾块后等待由同一 deadline 覆盖，无第二计时器无「或」分支；触发=置废 `attempt_id` 栅栏复用 #58 取消同款引擎侧中止 → 唯一 `error{TIMEOUT, retryable:true}` → `FAILED`，零后续事件无迟到 `segment_done`）；`FakeTtsEngine` 新增 `--fault-first-chunk-delay-ms/--fault-inter-chunk-delay-ms/--fault-model-invalid/--crash-after-chunks` 四个按触发点命名注入并各有行为测试；`tts.stats` 补 `first_chunk_timeout_count`/`inter_chunk_timeout_count`；`error_code_mapping_table` 扩为 -1..-15 逐码全表 + `runtime_negative_code_mapping_per_code` 运行期逐码事件断言（原始负码入 message 描述，stderr 脱敏日志不含文本）；崩溃路径 `--crash-after-chunks` 与外部 `kill -9` 双侧行为断言（唯一终态 error + 事件流关闭 + 无 zombie/孤儿 pgrep + 新 `open()` 起新进程），全部 E3 沙箱，不产延迟数字进矩阵 | 本 commit |
| 2026-12-26 | P5-V10 目标机 E4 验收 TEST-TTS-007（双实例段边界切换）正式跑分（#65） | `scripts/acceptance/tts-e4-{007.sh,007-driver.ts,007-stats.py}`（新建一键 E4 脚本族：双 provider 双 generation 转发泵（1.5× pace 注入 + B 优先插队 + 切换释放积压）、切换瞬间 /proc 隔离快照（PID/0700 scratch 目录 basename/VmRSS/ring memfd inode/pgrep）、cancel 与 kill -9 注入轮、账本重叠逐对求交与 discarded/submitted 恒等判定）、`evidence/tts/EV-TTS-007.md` 与 `raw/p5-v10-e4/`（preflight/verdict/driver/stats/事件与逐帧账本 JSONL×3/路由快照前后对比/pid 前后清单/服务符号表说明性快照，全入库无二进制）、`tests/acceptance-test-matrix.md`（007 回填 PASS）、`docs/11`（007 结果状态+Evidence ID）、`docs/13`（EV-TTS-007 台账行）、`lifecycle/P5/03` | TEST-TTS-007：Q18 双独立 OS 进程口径——ltvox-01（A，12 段 720 块）播放中提交 ltvox-02（B）段，B 首块 gen=2 段边界递增 `playback_generation` 切换（不触 `explicit_stop`），单条 `pw_stream` 输出；三轮（基线/切换中 `cancel()`/切换中 `kill -9`）`pw_stream` 逐帧账本新旧代区间重叠样本均 **0**，旧代切换后零输出（首个 gen-2 行后无 gen-1 行 + `discarded_stale_frames=180`×480=账本断口 + `submitted 898=账本 718+180` 恒等），迟到旧代 621 块块缝整体拒绝；进程隔离证据（双 PID 切换瞬间存活、scratch 目录/环 memfd inode 互异、RSS 各 ~8.5 MB、每 session 独占进程 pgrep=2）+ 上游全局 arena 限制说明性对照；注入轮零孤儿进程、临时目录零残留、事件流终态唯一（引用 #58 V3 语义，无服务侧改动）；`ring_dropped=0`、`peak_staged=200`、`invalid_submits=0`、欠载 244 帧（切换静音间隙）如实记录；verdict 80 项机器检查全真；Profile V 治理（快照/trap/残留 0/未碰 60·61·73/无 sudo）随跑落盘；无双重发声听测受用户音量 ~5% 限制留人工复核位 | 测试提交 + 本回填提交 |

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

### P5-V9 偏差与决策

1. **慢合成场景以「受控 pace 转发注入」实现而非引擎减速**：LtVox 真引擎在本机合成速度约 122× 实时（EV-TTS-003 事件流可复核），无速率旋钮（DEC-P5-001 禁变速），工单口径「慢合成（受控 pace <1x 实时）」落在 TS 转发泵：按累计已供音频秒数 ÷ pace 的截止时刻投放 harness stdin（实测 span/audio = 2.00 = 1/0.5），供应侧真欠载、设备侧零填如实发生；泵侧统计入 driver JSON 并由 verdict 机器复核注入有效性，避免「名义慢合成实际仍快供」的假场景。
2. **004 采样接缝选择 harness 主循环而非外部轮询**：`FrontierMonitor.sample(submitted_samples, consumed_samples)` 每 ~5 ms 已在 harness 主循环运行（#62 落地下沉的计数接缝），本切片仅增 `--frontier-log` 把每次采样连同 `staged_frames`/违例计数导出 JSONL，终值与逐行复核、逐帧账本三路互证；不改 `playback_driver.*` 任何既有逻辑，CI 无 PipeWire 测试不受影响。
3. **「不越已 stage 边界」的口径落点**：docs/11 原文为「单调且不超已 stage」。判定实现为三重等价/更强复核：采样行恒 `consumed ≤ submitted`（submitted 即已提交入 staging 环的每声道 48k 样本前沿）、逐帧输出账本 `end_sample` 末值 ≤ `submitted_samples` 终值且行首尾相接总和 = `output_samples`、`ring_dropped=0` 前提断言（若曾 drop-oldest 则该不变量失去意义）。
4. **多段连发（fast-burst）不调 `explicit_stop`、不 bump generation**：P8 标准用法 4 段独立 `segment_id` 背靠背入队即形成「供大于求」，播放代际保持 1、无 stale 丢弃（`discarded_stale_frames=0`），与 007 切换判据无耦合；段间切换语义归 #65。
5. **共享 preflight 库新增每跑快照副本**：两测试共写 `raw/p5-v9-e4/preflight.txt` 会互相覆盖，wrapper 在 `e4_preflight` 后复制为 `preflight-002.txt`/`preflight-004.txt` 分别入库，负载/并发/pgrep 现场各归各证。
6. **`tts-e4-driver.ts`/`tts-e4-stats.py` 为 #63 落地的共享工具，本切片纯增量扩展**：`--test` 枚举与 `spawnHarness`/`FeedPump` 签名向后兼容（001/006 路径与产物字节级不变，`--frontier-log` 默认关闭），未触碰 #58 并行拥有的 `native/services/tts-ltvox/session.*`、`src/tts/*`、`tests/contract/tts-*`、`mock-tts.ts`。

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

### P5-V4 偏差与决策

1. **看门狗只有一个 deadline、一个判定线程**：首包 3 s 与块间 2 s 不是两个计时器——会话层 watchdog 线程持同一个 `watchdog_deadline_ns_`：`run_segment` 进 `synthesize` 前置 3 s 首包窗口；每次 Sink 回调到达把首包窗口收口并推至 2 s 块间窗口（docs/20 §首包超时以「回调到达」为界），回调返回再推 2 s（覆盖尾块到调用返回的等待）；`synthesize` 返回的**第一条语句**（拿锁之前）即取消。触发时唯一动作是置废当前 `attempt_id` 栅栏——与 #58 取消路径同源的引擎侧中止——残余块按「栅栏已废」拒绝、`-15` 走静默丢弃分支，故超时终态天然唯一、零后续事件、无迟到 `segment_done`，不需要为超时另设中止标志或事件过滤（docs/20 §错误、超时与恢复实现口径）。
2. **超时终态与取消/替换竞态由同一临界区裁决**：fire 判定在 session `mutex_` 内复核「仍在 `synthesize` 内 + 栅栏仍活 + 非终止态」，任一条不满足即 stand down——`tts.cancel` 已把 `watchdog_armed_` 清零并接管终态，revision 替换置废栅栏后由替换语义静默续跑；因此 `TIMEOUT`/`CANCELLED`/`UNAVAILABLE` 三方互斥、每会话至多一个终态 error（ctest `cancel_during_synthesis_*` 与 V4 五例同框回归通过即为证）。
3. **`--fault-model-invalid` 定为运行期语义**：docs/20 §故障注入把该参数说明为「模拟引擎返回 `-14`（验证 `UNAVAILABLE`/拒启）」，本切片实现为 `synthesize` 直接返回 `-14`（运行期映射 `UNAVAILABLE`/`retryable:false`/`FAILED`）；**启动期** `-14`/坏 blob/`/tmp` 路径拒启已由 P5-V5（#60）的「LTVOX 拒启」契约用例（`exited before LISTENING (2)` × 缺失/坏 magic/`/tmp` 三例，opt-in 目标机）与 ctest `diis_tts_ltvox_reject_tests`（无条件注册）覆盖，本切片按工单口径引用不重跑，Fake 引擎不重复实现拒启分支。
4. **逐码映射以「未列举负码走默认分支」收口**：`runtime_negative_code_mapping_per_code` 把 -1..-15 每个负码（含 spec 未列举的 -7/-9/-10/-16）逐码跑通运行期事件流，断言映射 `ErrorCode`、`retryable`、`message` 含原始负码、**不含 segment 文本**、终态唯一与 FAILED 拒绝再提交；默认分支统一 `UNAVAILABLE`/`retryable:false`，不新增 `ErrorCode`、不按子码放宽重试（docs/20 映射表该行原「`true`（视子码）」混合口径按 issue-55 §其他错误映射收口为单一 `false`，已同步文档）。
5. **崩溃注入计数口径沿用 sink-error 先例**：`--crash-after-chunks N` 以引擎 Sink 回调计数（200 样本/次）为准，`N=0` 沿用「首个已提交输出块之后」= 5 次回调的既有简写；`std::abort()` 使子进程以 `SIGABRT` 异常终止，与外部 `kill -9` 同走「子进程异常退出/UDS 断连 → 客户端唯一 `error{UNAVAILABLE, retryable:false}` + 事件流关闭」映射（docs/20 §进程崩溃与连接断开，#56 起既有实现，本切片补行为断言）。崩溃后不做任何旧 session 复活：测试以同 Provider 新 `open()` 断言新 pid 完成合成、旧 pid 无 zombie（`kill(pid,0)` ESRCH）、以 socket 目录路径 `pgrep -f` 断言无孤儿残留。
6. **计时断言只验边界不产数字**：E3 侧对首包超时断言 error 落在 [2.8 s, 3.45 s]、块间落在 [1.7 s, 2.9 s]、持续回调对照组断言总时长 ≥3.5 s（>1.75× 块间窗口）仍零超时——区间仅为证明「触发源于冻结窗口而非引擎返回时刻」的行为断言，一律不写入验收矩阵、不冒充 `TEST-TTS-001` 首包延迟或任何 E4 数字（CODING_STANDARDS §6）。
7. **`end()` 在超时后的行为**：超时 terminal 已关闭事件流，`end()` 依 #58 既有分支即时 resolve（不等待永不到来的 `tts.ended`）；`emit_ended_locked` 的 FAILED 抑制保证终态后无终止帧，契约客户端用例即按此断言 `consumed` 自然结束。
### P5-V12 盲听评分工具（#67 工具切片，负责人指定）

1. **交付边界：工具不代评分**：MOS 必须真人（#67/issue 背景），`tts-blind-score.py` 只做播放驱动、录入校验、持久化与解盲聚合；一切分数来自负责人本人键入，工具无法自造（非法输入重提示、终稿每样本恰一个整数分、覆盖式）。
2. **映射防火墙落点**：评分循环只读 `<EVAL_ROOT>/blind/questions.json`（prepare 步骤从 mapping 拆出的 code→{subset,text}，无候选字段）与 `pack/*.wav`；`mapping.json` 仅在评满后的解盲阶段打开，且先按仓内清单校验 `blind_codes_sorted_sha256` 与 `mapping_sha256` 才揭示。门控单测 `test_mapping_never_opened_while_scoring_all_but_last`（builtins.open 全程 spy，评至 7/8——等价真包 159/160——mapping 零次打开、屏幕无候选名），并有 `test_session_survives_mapping_deleted`（映射删除后评分照常）与 `test_mapping_opened_only_after_every_sample_scored`（对照组：评满才允许读）三向锁死。
3. **续评与防串包**：进度按样本级 `updated_at` 实时原子落盘（tmp+fsync+rename），重启从首个未评样本继续、可跳回改分；进度文件绑定盲序 digest，与清单不符直接拒载（`test_progress_from_foreign_pack_refused`）。
4. **设备纪律（交付时实况）**：本机 #65 E4 物理播放占用中，全部自动化自测走合成 fixture 盲包（tmp 内 8 条 <1s 正弦 wav）+ `--dry-run`；真包仅跑 prepare→首条 dry-run 播放→`q` 退出冒烟（0 评分落盘，不触碰音频设备），pw-play/aplay 回退顺序由单测断言。
5. **汇总口径**：`evidence/tts/blind-mos-summary.md`（先占位骨架，评满后由工具整体重写）含总体/候选×子集 MOS（均值/n/min/≤2 数）、≤2「不可懂」清单（候选/item_id/子集/备注=根因位）与 3.5 线达标与否的**数据事实**；选型结论与 OQ-12 定稿仍归 #67 人工回收环节。仓内入库仅汇总 md + `raw/blind-scores-final.json` 文本终稿。

### 评审修复 A（Standards + Spec 两轴 code review 收口，worktree `p5/fix-a`）

本节记录两轴 code review（`review-standards.md` / `review-spec.md`）中「代码/契约/文档」相关条目的修复；TDD 纪律为每项先落失败测试/行为断言再接地。

**Standards**

1. **§4.1 TS `finally` 清理缺口**：`tts-real-service.test.ts`「核心不变量 1」「open() 托管独占子进程」两例改为 `try { …speak/waitUntil/断言… } finally { await session.close(); }`，`tts-conformance.ts` 的 `ttsCancellation`/`ttsCloseIdempotent` 断言移入 `try`、清理入 `finally`——断言/`waitUntil` 超时不再泄漏每会话独占子进程与 0700 临时目录。评审把「握手与消息纪律」也列为缺口属误判：该例 `close()` 本就是 open 后第一条语句、且断言正是要核验含 `tts.close` 的出向 trace（close 必须在断言前），无前置断言可泄漏，故不改并加注说明。并新增行为断言 `断言失败触发 finally 清理，无残留服务进程`：故意在 `open()` 后抛断言失败，验证 `finally` 仍回收子进程与临时目录（`assertReclaimed` 断言 pid 已死、socket 目录已删），锁定 §4 纪律。
2. **§4.1 C++ 停驻挂死守卫**：根因是 `~TtsSession`/`close()` 在 `join` 前无法唤醒停在 `FakeTtsEngine::parkAtSinkFault()`（等 `fault_released_`，与 `stop_` 无关）的 worker，断言在 `releaseSinkFault()` 之前抛出会挂死 ctest。修在通用接缝而非改测试体：`ITtsEngine` 新增默认 no-op 虚函数 `on_session_terminating()`，`FakeTtsEngine` 覆写为释放停驻，`TtsSession::close()` 在 `join` 前调用之——`LtVoxEngine`（本切片不改）因默认实现零影响。新增回归 `parked_sink_fault_close_joins_without_explicit_release`（park 不释放直接 `close()`，限时断言 join 完成，红为挂死→ctest 超时、绿为自释放）；受影响三例（`tts_tests.cpp:396/441/552`）现由 `close()` 自愈，无需逐例守卫。
3. **2.3 终态谓词/清队列助手**：`session.h/.cpp` 抽出 `is_terminal_locked()`（CANCELLED/FAILED）与 `drop_queue_locked()`，替换 `session.cpp` 五处终态谓词与四处 `queue_.clear()+queued=false`，取消/关闭/超时/错误四路清队列收口。
4. **2.7 诊断字符串统一**：新增 `TtsSession::format_engine_diagnostic(DiagKind, rc_or_limit, last_error)`，`emit_error` 与 `fire_timeout_locked` 的 stderr 行与事件 `error_message` 共用同一脱敏字符串（引擎名+原始负码/窗口+映射，绝不含段文本）。
5. **3.1 `--voice` 启动校验**：`main.cpp` 解析后以 `voice_supported()` 拒绝非法 `--voice`（非零退出），与 `TtsSession::open` 白名单口径一致，不再经 `voice_number()` 静默折到 1。
6. **3.2 `tts.end_ack` 区分 draining/ended**：`connection.cpp` 依 `session.ended_emitted()` 回 `"ended"`（已排空会话 `end()` 同步发 `tts.ended`）或 `"draining"`；`docs/20` §控制面协议 `tts.end` 行同步为 `{status:"draining"|"ended"}`。
7. **3.6 `handle_request` 返值改 void**：`connection.cpp` `handle_request`/`handle_ring` 全部 `return true` 改 `void`，连接关闭只由 `should_close` 与 poll 循环决定（消除形同虚设的布尔）。
8. **暂缓项（P5 收尾后独立切片）**：2.1（IPC 样板收拢）、2.4（`RingPublisher`）、2.5（`SessionEvent` 变体化）、3.4（`_tts_paths.py`）属跨模块大重构，本次不动，按评审 §5 优先级留后续切片；2.6（`clear_stop`）属 `native/audio-worker/**`（fixer B 所有），未触碰。

**Spec**

9. **P1-3 服务端 `ignored_message_count`**：`SessionStats` 增 `ignored_message_count` + `TtsSession::record_ignored_message()`，`connection.cpp` 在「无 `type`/未知请求类型/JSON 不可解析」三处计入并随 `tts.stats` 下发；语义 reject（如 `revision:0`）不计入。ctest `stats_report_ignored_message_count` + 契约 `服务端 tts.stats 暴露 ignored_message_count` 断言线上字段。选择「补字段」而非删 docs/20 承诺：docs/20 §诊断指标已把该计数器列为服务端字段，补字段即令线上与权威规格一致。
10. **P1-4 language 必填仅 zh-CN|en**：`provider.ts` 去掉 `open.voice.language || … || "zh-CN"` 兜底（wire 取已校验的 `voice.language`）；`mock-tts.ts` `open` 补 `language` 白名单 + `format` 白名单（真实/Mock 同拒）；共享断言 `ttsOpenNegotiationReject`（Mock/真实两侧各跑）核验非声明 `language`/`format`/`channels`/`f32le` 在 `open` 即拒 `UNSUPPORTED` 且拒绝后 provider 仍可用。受影响的 P2 基线契约 `con-001`/`con-007` 用 `revision:0` 依赖旧宽松 Mock，已就地改 `revision:1`（新行为下正确）。
11. **P1-5 revision 下界**：`mock-tts.ts` `revision < 0` 改 `< 1`，与真实客户端一致；共享断言 `ttsRevisionMonotonicReject` 增 `revision:0` 用例（两侧同拒）。
12. **P1-6 open 错误码**：`provider.ts` abort 前检查改抛 `TtsControlError("CANCELLED", …)`；`spawn.ts`「缺二进制/未就绪/提前退出/启动 error」统一 `TtsControlError("UNAVAILABLE", …)`。契约 `open 失败带 DiisError.code` 断言 CANCELLED/UNAVAILABLE。
13. **P2-10 TS 侧路径解析**：新增 `src/tts/config.ts`（`resolveServiceBin`/`resolveTtsLaunchConfig`），复用 P2 `src/config/paths.ts` 展开相对/`~`/`${HOME}`/`${DIIS_ROOT}`，支持 `DIIS_TTS_SERVICE_BIN/ACOUSTIC/VOCODER/LEXICON/VOICE`（及 `MODEL_DIR/SPK_*`），`/tmp` 与硬编码家目录经 `forbidTmp`/`hasHardcodedUserHome` 拒启；`provider.open()` 先解析、`!ok` 抛 `UNAVAILABLE` 拒启。单测 `tests/unit/tts-config-paths.test.ts`（含 `/tmp` 拒启透传口径、env 覆盖、option 优先）。
14. **P2-12 capabilities 逐字全表**：`ttsCapabilitiesContract` 扩到 `tool_calling/barge_in_signal/timestamps/text_audio_alignment/languages/output_formats(16/24/48k)/max_session_seconds/context_limit_tokens/resource_profile` 全字段；`mock-tts.ts` `capabilities()` 对齐真实表（`languages:["zh-CN","en"]`、`output_formats` 16/24/48k），Mock 不再给出虚假安全感。
15. **P2-13 `end()` 边界句**：`docs/20` §`end()` 用法约定补「调用方停止消费时 `end()` 不保证 resolve（背压使服务既不发 `tts.ended` 也不断连）」边界。
16. **P2-14 docs/20 状态与模块清单**：L57 去 `session.ts` 漂移（`TtsServiceSession` 在 `provider.ts`，并补列 `config.ts`）。状态行**保持 `Draft` 不改**：本仓设计文档惯例（`docs/03`/`docs/05`/`docs/21` L3 均「状态：Draft」）即如此，单改 docs/20 会破坏 docs/15 门禁第 5 项的状态口径一致性，故按惯例处理、目录无需同步。
17. **P2-9b `--stat` 口径**：`docs/20` 参数表实际**未列** `--stat`（仅 GitHub spec issue-55 §运行期参数提及），ASR 服务同样无 `--stat`。诚实且最小的一侧：本服务**不实现** `--stat`（无 ASR 先例可依，且实现将按 §5 触发「新参数必配行为测试」成本、与首包/RTF 统计归 E4 harness 的职责重复）；`docs/20` 无列可删，故仅在此记决策与 spec 差异留痕。正式 `DEC-P5-*` 登记归 `lifecycle/P5/04`（fixer B 所有权），本节以日志记明。

**待主代理验证**：`npm run check`、`ctest --test-dir build/native -R diis_tts`、`node --test tests/contract/tts-*.test.ts`；§4.1 五处与停驻回归在引入守卫前后行为一致。

## P5 评审修复轮（B 节，p5/fix-b：E4 证据真实性与可复现性）

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | P5-FixB1 `TEST-TTS-007` 重叠度量改设备写出时钟（P0-1）并重跑 001/007 | `native/audio-worker/core/playback_driver.{h,cpp}`（`PlaybackLedgerEntry.written_ns`、`mark_written` 写出时刻记账、写游标稠密）、`core/pipewire_playback_sink.cpp`（帧末字节写入 buffer 时 `mark_written(steady_now_ns())`）、`cli/tts_playback_harness.cpp`（账本 JSONL 增 `wts_ns`）、`tests/playback_driver_tests.cpp`（emit 帮助/新用例 `write_clock_ledger_books_only_written_frames_verbatim`/clear_stop 用例改写）、`scripts/acceptance/tts-e4-007-stats.py`（写出墙钟窗口交集+逐行 stale-written 判定，废除断口恒等）、`evidence/tts/EV-TTS-003.md`/`EV-TTS-007.md` 重写与 `raw/superseded-20261226/` 归档、矩阵/`docs/11`/`docs/13`/`scripts/_data.py` 同步、`lifecycle/P5/03/04` | 评审证实旧账本按提交侧游标生成，新旧代区间不可能相交，判据构造恒 0 不可证伪 | 判据直接核对设备写出墙钟（可检出泄漏/交错/尾片写出）；重跑三轮 overlap=0、stale_written=0、86 项全真 PASS，001 p95=4.96 ms 仍 PASS；ctest playback 全绿 | （本分支本地提交） |
| 2026-12-26 | P5-FixB2 E4 工具链收拢与可移植（P1-7、Standards 2.2/2.6/3.3、§4.1 缺口） | `scripts/acceptance/tts-e4-preflight.sh`（`LTVOX_*` 环境变量 + XDG 缓存回退替换 `$HOME` glob、新增 `e4_run_driver` 统一 node/tee/DRIVER_RC/stats）、五个 `tts-e4-00{1,2,4,6,7}.sh` 收敛为 ~10 行、`tts-e4-007.sh` 走 `$SERVICE_BIN`、`tts-e4-007-driver.ts` runPhase 全程 `finally` 清理（含 kill -9 段）、`native/audio-worker/core/playback_driver.{h,cpp}`+测试删 `BackpressureSubmitter::clear_stop` | 评审列出本机专有 glob 阻碍换机复现、五 wrapper 重复 ~40 行、投机接口、构建目录写死、断言失败会泄漏双服务进程 | 一键脚本仅依赖环境变量或 spec 承诺的缓存布局；007 任一轮中途失败不再残留服务/harness；换机复现路径有明确报错指引 | （同上） |
| 2026-12-26 | P5-FixB3 E4-001 补 docs/21 必含指标（P1-8）与 P2-11 矩阵补跑 | `scripts/acceptance/tts-e4-driver.ts`（ack RTT、`service_first_chunk_ms`/RTF 派生、`MemSampler` 100 ms /proc 采样）、`tts-e4-stats.py`（表 2 列与 `docs21_required_columns_present` 检查）、`tts-eval-ltvox-batch.py`（style 泳道隔离）、新 `tts-eval-service-matrix.ts` + `package.json eval:tts:svc-matrix`、`evidence/tts/tts-batch-manifest.schema.json`（矩阵可选字段）、`tts-eval-verify.py`（新泳道清单纳入校验）、`evidence/tts/raw/ltvox-*-style{0,2,3}-batch.json`×9、`ltvox-*-svc{16000,24000,48000}-batch.json`×9、`ltvox-svc-matrix-run-index.json`、`P5-V11-EVAL-REPORT.md` | docs/21 §报告口径表 2 与 §合成参数矩阵的指标/扫描义务未产出（P1-8/P2-11） | 首包表列全实测（p95 4.96 ms、svc_first p95 4.85 ms、RTF 0.0092、PSS 5,187 kB、112.08 s/1,120 条）；style 0/2/3 补扫 1080 句与服务矩阵 1080 句全成功（style 0–3 合计 1440 句）、24k/48k 时长误差精确 0（DEC-P5-009 记 CER 不适用口径） | （同上） |

### P5-V12 定稿（#67：评分回收、报告定稿与 OQ-12 TTS 侧收口）

1. **定稿载体选新文件而非改写 V11**：`evidence/tts/P5-V12-QUALITY-REPORT.md` 为 docs/21 §报告口径必含表（表 1–7）全集定稿；[P5-V11-EVAL-REPORT.md](../../evidence/tts/P5-V11-EVAL-REPORT.md) 保留为自动化部分数据记录，其「留 #67」三节改为指路定稿（缺口闭合留痕，不改写原始数据事实）。
2. **style CER 扩跑实走全量 1080 条、未抽样**：决策树第一分支落地——`tts-eval-cer.py` 增加 `--style` 泳道参数（清单/WAV/输出按 `<voice>-style<N>` 泳道寻址，主批路径行为字节级不变），9 泳道串行跑完（≈452 s 总墙钟，P4 服务链、不占音频设备，符合 docs/21 §运行隔离串行纪律）；产物 `raw/cer-ltvox-<nn>-style<N>.json`×9＋`raw/cer-style-summary.json`，数字仅同集相对比较。**结论**：style 间 CER 均值差 ≤0.031、处裁判底噪量级，不足以推翻 style=1 基线；推荐 style 维持 `1`（natural），ltvox-03/s0 最低（0.1096）如实披露为观察。
3. **低分根因按「文本模式＋同句 CER 对照」起草**：23 条 ≤2 样本逐条回填 `blind-mos-summary.md` 根因列与定稿报告 §表5 统计（四类：多音字/同音近音 11、英文词发音 7、漏读顿挫 5、数字量词混淆 1），**一律标注「起草待复听」**、待负责人逐条复听确认；分数零改动，未四舍五入。发现 4 条「CER≈0 而人评 ≤2」（字母拼读被 ASR 拼回、声调/同音层不分字）——作为裁判底噪直接旁证写入报告，反哺 docs/21 §原则3。
4. **负责人裁决登记为 DEC-P5-010 而非仅口头引用**：主推荐 ltvox-03（style=1）＋MeloTTS 定位 P10 备用切换候选系负责人已录裁决，本工单逐字执行；以 DEC 行落 `lifecycle/P5/04`（裁决人＝项目负责人、登记人＝AI，2026-12-26），docs/13 OQ-12 行/进展段与 `EV-TTS-008` 相互引用。**OQ-12 保持 Open**（关闭归负责人，#68 矩阵回填后）。
5. **EV-TTS-008 用「人工」独立等级口径**：docs/21 证据等级只有 E3/E4，人工盲听是第三口径——台账行标注「人工（负责人本人盲听；与 E3 分道，也不冒充 TEST-TTS 判据数字）」，报告头部三口径分道声明；答题表汇总区保留负责人签署位（听评人/日期），并注明 160 行纸面留白是原始盲序模板、评分事实源为工具持久化 JSON。
6. **V11 报告中「盲听 MOS 与 OQ-12 留 #67」两节按回收结果改写指路**，其 NOT RUN 历史语义保留在句内（「本节当时为 NOT RUN」），避免定稿后出现双头结论。
7. **自然度观察项未录入如实披露**：负责人仅录可懂度主分（工具字段 `naturalness` 全 null、`note` 全空），表 5 按数据事实显示「—」，不代填、不作为任何结论依据。

## P5-V13 门禁收尾（#68：全量回归、EV 引用回填与送签材料）

1. **全量回归（合并后 tip `fdca642`，2026-12-26 本机复跑，全绿）**：`npm run check` TOTAL_FAIL 0（unit 15/15、python 全过 2 skip；注意 `check` 需在 native 构建后运行，否则 `tests/unit/control-client.test.ts`/`playback-cli.test.ts` 6 例以 `missing … (build native first)` 报错——为既有构建顺序依赖，非代码缺陷，首轮按「先 check 后 build」误序复现，按 README 口径 `test:native` 先行后全绿）；`test:native` 9/9、`test:native:pipewire` 9/9、`test:native:model-services` 12/12（`diis_tts_tests` 46 例 0 失败）；`test:contract` 126 tests：120 pass/0 fail/6 skipped；`demo:tts` OK（E3 十块流式闭环）；目标机 opt-in：`test:ltvox:target` 3/3、`test:tts:playback:target` verdict PASS（冒烟输出留会话临时目录，未覆盖已入库 EV-TTS-002 证据）。无失败暴露，P5 代码零改动。
2. **EV 引用回填**：新建 E3 证据记录 [EV-TTS-009](../../evidence/tts/EV-TTS-009.md)（TEST-TTS-005）与 [EV-TTS-010](../../evidence/tts/EV-TTS-010.md)（TEST-TTS-003），登记 `docs/13` 台账行并替换 `docs/11`、`tests/acceptance-test-matrix.md`、`lifecycle/P5/03` 各处「随 #68 回填」占位；两条均标注 E3 级不冒充 E4。E4 链 001/002/004/006/007 → EV-TTS-003..007 已齐。
3. **文档收口**：`00` 泳道/任务勾选/元数据更新；`03` 状态 Planned→In Review、新增 E3/E4 分道表与证据构建基线一致性注记（FixB 遗留：E4 数字产自 97b0a18..39861ad 区间 fix-b 构建，评审修复不改时序语义）；`04` DEC-P5-001..010 齐目核对；`05` 以 **Pending 送签** 产出（不填 APPROVED）；`06` 按 P6 入口条件填写交接。`docs/13` RK-04/13/19 缓释更新落 `lifecycle/P0/RISK-REGISTER.md`（P4-V11 #53 先例同位置），OQ-12 保持 Open、进展段已指向定稿报告；状态镜像四文件维持「P5 进行中」口径（P5 未签字，不改写为完成态）。
4. **红线遵守**：未关闭任何 GitHub issue（#55/#6/#67/#68 均保持现状待负责人）、未 push、盲听 23 条根因保持「起草待复听」、答题表保留签署位。

### 评审后环境与护栏收尾（retro，2026-12-26）

评审两轴后落地的环境护栏（本地 commit，未 push）：`pretest:unit` 在缺 `diis_playback_cli`/`diis_test_control_server` 时自动先跑 `test:native`（消除 worktree 首轮假红）；`test:contract(:only)` 套件后跑 `scripts/guard-no-orphan-services.sh` 兜底 §4；`validate.py` 新增 `spec-paths-exist` 与 `spec-cli-flags-match-service`（docs/20、docs/21 冻结基线 ↔ 仓内现实双向一致），据此修正 `docs/20` §运行期权重路径的 flag 漂移（`--speaker-dir`/`--voice-id` 为草案遗留名，实现与目标机证据均用 `--voice`/`--spk-dir`/`--model-dir`，docs 对齐实况，非语义变更）；`CODING_STANDARDS.md` 增 §8「判据须可证伪」（源自 TEST-TTS-007 P0 发现）；AGENTS.md P4 段瘦身为指针；implement-spec skill 增补 worktree 绝对路径纪律与 merger 前置洁净检查；`docs/agents/issue-tracker.md` 增批量拉取口径。
