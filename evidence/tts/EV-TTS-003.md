# EV-TTS-003 TEST-TTS-001 首包延迟 E4 正式跑分（目标机，真引擎全链实播）

> 文档版本 0.3.1 ｜ 状态：Draft ｜ 更新：2026-12-26（评审修复轮 P1-8 重跑，原 P5-V8 轮数值标注于下） ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [阈值冻结](#阈值冻结) · [环境](#环境) · [操作步骤](#操作步骤) · [原始结果](#原始结果) · [docs/21 首包与性能表](#docs21-首包与性能表p1-8-补列) · [结论](#结论)

## 范围

工单 #63（P5-V8）`TEST-TTS-001`（E4，目标设备）正式跑分记录：真 LtVox 引擎（pinned upstream `811d669`，`DIIS_BUILD_LTVOX_TTS=ON` 构建）+ 真实 `src/tts/` 服务客户端逐段 `speak()` 中文文本，事件流经长度前缀二进制管道实时转发 `diis_tts_playback_harness`（native 播放驱动）→ P3 `PlaybackController`/`FrameRing` → `pipewire_playback_sink`（`PW_DIRECTION_OUTPUT`）在物理默认 Sink（node.name 运行时查询）实播。统计 `first_audio_ms`（自 TS 调用 `speak` 起至收到该段首个非空 `TtsEvent.audio`，`docs/21` §指标定义）p50/p95，对照冻结阈值 p95 ≤ 1.0 s 判定。样本 N=30（≥20），文本取冻结评测集 `base` 子集全部 30 条（`corpus_sha256 f490f03b…d47d1a7c`，P8 标准用法：每段独立 `segment_id` + `revision:1` + `final:true`）。

**评审修复轮（P1-8）说明**：`docs/21` §报告口径表 2 要求首包表并列 `service_first_chunk_ms`、实时 RTF、进程 PSS 峰值/RSS HWM 与采样时长/条数，原轮（2026-12-26 14:23 起跑）未产出这些列。本轮在**同一冻结阈值、同一构建链、同一文本集**下重跑 E4-001 并由 driver/stats 补采全部必含列；原始轮 raw 产物按字节保留于 [raw/superseded-20261226/p5-v8-e4-001/](raw/superseded-20261226/p5-v8-e4-001/)（含其 verdict/driver/账本/路由快照），本轮数字为现行判据。重跑属同轮正式证据修正（阈值不变、不重开 smoke、不放宽判据）。

不包含：`TEST-TTS-002/004` 正式判据（归 #64）、005/007（归 #64/#65）、音质/CER 结论。全部为 E4 真引擎数字，沙箱（E3）与 Fake 引擎结果零混入（`e4_preflight` 强校验引擎与构建路径）。

测量口径（重要）：单 session 内逐段 speak，前段 `segment_done` 送达后才发起下一段——每个测量时刻引擎处于空闲起步态，`first_audio_ms` 反映服务/引擎出包响应而非队列排队；播放转发改经内存队列与设备 1× 消费解耦（harness 侧保留 2.0 s 逻辑水位门控与真实背压），避免播放节奏污染首包测量。播放链路完整性由 harness 统计独立证明（见原始结果）。

## 阈值冻结

依 DEC-P5-005，正式跑分前一次性冻结（Proposed → 生效），跑分后禁止放宽：

- 冻结记录：[raw/threshold-freeze.json](raw/p5-v8-e4/threshold-freeze.json)，`frozen_at = 2026-12-26T14:22:47+08:00`
- 冻结值：**p95(first_audio_ms) ≤ 1.0 s**（保留 Proposed 值原样，未调整）
- 依据：首轮 smoke（N=6，`build/` 下临时目录，非正式样本、不入库、不计入统计）观测 p95=3.6 ms，量级与 Proposed 阈值一致，无需一次性调整
- 原正式跑分开始时间：`2026-12-26T14:23:15+08:00`（晚于冻结 28 s）；**修复轮重跑开始时间：`2026-12-26T17:17:33+08:00`**（driver `run_started_at`，同样晚于冻结记录；stats 校验 `freeze_recorded_before_run`/`threshold_not_widened` 两项继续通过）
- 同步登记：`lifecycle/P5/04-DEVIATIONS-AND-DECISIONS.md` DEC-P5-007

## 环境

目标机（本机，见 [EV-ENV-001](../environment/EV-ENV-001.md) 与 [EV-TTS-001](EV-TTS-001.md) 口径）：Deepin 25 / 内核 6.18.63 / x86_64；node v24.18.0；PipeWire 1.6.4 / WirePlumber 0.5.14；物理默认 Sink `alsa_output.pci-0000_03_00.6.analog-stereo`（运行时 `pactl get-default-sink` 查询，无写死 ID）。构建目录 `build/native-ltvox`（`-DDIIS_BUILD_MODEL_SERVICES=ON -DDIIS_BUILD_LTVOX_TTS=ON -DDIIS_BUILD_PIPEWIRE_BACKEND=ON`，上游 pin 在 preflight 复核一致）。LtVox 树解析走 P1-7 后的可移植口径：`LTVOX_UPSTREAM_DIR`/`LTVOX_MODEL_DIR` 环境变量显式指定（本机指向持久上游 checkout），不再依赖任何工作区专有 glob。跑前串行纪律检查：`pgrep` 并发音频/评估进程 0；负载快照与内存见 [raw/preflight.txt](raw/p5-v8-e4/preflight.txt)（本轮 17:17 现场）。

## 操作步骤

一键复现（在仓库根；Profile V 纪律与统一 driver 调用内置于 wrapper/preflight 库——Standards 2.2 收拢后 001–007 五个 wrapper 共用 `e4_run_driver`）：

```bash
export LTVOX_UPSTREAM_DIR=/path/to/ltvox-esp32c3          # 或置于 ${XDG_CACHE_HOME:-$HOME/.cache}/diis/ltvox-esp32c3
export LTVOX_MODEL_DIR=$LTVOX_UPSTREAM_DIR/models
scripts/acceptance/tts-e4-001.sh
# = tts-e4-preflight.sh（自检+并发检查+负载快照+路由快照/trap 安装）
# + e4_run_driver：node --experimental-strip-types scripts/acceptance/tts-e4-driver.ts --test 001 …（tee 与 DRIVER_RC 捕获统一收拢）
# + .venv/bin/python scripts/acceptance/tts-e4-stats.py --test 001 …
```

driver 行为：spawn harness（`--rate 16000 --channels 1`，`--stats/--ledger` 落盘）→ `TtsServiceProvider`（engine `ltvox`，voice `ltvox-01`，style 1）open 16k/mono/s16le session（epoch 2）→ 30 段逐段 speak 并等待各自 `segment_done` → 每个非空 `audio` 事件写 `{u32 pcm_bytes, u32 generation=1}+payload` 到 harness stdin → `end()` 排空后 harness 走 EOF 自然播完（无 `explicit_stop`，无自动重播）。P1-8 新增测量：每段记录 `speak→tts.speak_accepted` 控制面 RTT（用于 `service_first_chunk_ms` 分解）；服务与 harness 两进程以 100 ms 周期经 `/proc/<pid>/smaps_rollup`（Pss）与 `/proc/<pid>/status`（VmHWM）只读采样，全程跨度与条数计入 driver JSON。

## 原始结果

判定汇总（[raw/EV-TTS-003-verdict.json](raw/p5-v8-e4/EV-TTS-003-verdict.json)，13 项 checks 全真，含新增 `docs21_required_columns_present`）：

| 指标 | 本轮值 | 原轮值（superseded） |
|---|---|---|
| 样本数 N | **30**（全部完整，0 缺样、0 error 事件、0 speak 失败） | 30 |
| first_audio_ms p50 | **3.33 ms** | 3.3 ms |
| first_audio_ms p95 | **4.96 ms**（线性插值法，同 numpy 默认） | 5.22 ms |
| min / max | 2.25 / 6.36 ms | 2.25 / 5.58 ms |
| 冻结阈值 | p95 ≤ 1000 ms（生效，未放宽） | 同左 |
| 判定 | **PASS** | PASS |

两轮 p95 差 0.26 ms（<16k 首块 60 ms 时长的 1/200，属事件派发抖动），无劣化；本轮样本、全部 30 个排序值与派生列在 verdict/driver JSON：[raw/EV-TTS-003-driver.json](raw/p5-v8-e4/EV-TTS-003-driver.json)（samples 明细含 `ack_rtt_ms`/`service_first_chunk_ms`/`synth_span_ms`/`rtf_online` 与 `memory_sampling` 块）、[raw/EV-TTS-003-verdict.json](raw/p5-v8-e4/EV-TTS-003-verdict.json)（sorted_ms 全列表 + docs/21 汇总列）。逐事件时间线 [raw/events-tts001.jsonl](raw/p5-v8-e4/events-tts001.jsonl)（1888 audio + 30 segment_done；harness 逐帧账本 `ledger-tts001.jsonl` 不入库，`.gitignore` 覆盖）。

播放链路（harness stats，[raw/stats-tts001.json](raw/p5-v8-e4/stats-tts001.json)）：

| chunks | output_frames | 播放秒数 | ring_dropped | peak_staged | underrun | 前沿违例 | backpressure | exit |
|---|---|---|---|---|---|---|---|---|
| 1888 | 11,240（写出账本 5,395,200 样本 = 提交样本恒等，≈112.4 s @48k，与送播 3,596,800 B/16k 吻合；写出时刻账本 P0-1 修正后 `Σ(end−start)≡output_samples≡submitted_samples`） | 112.163 | **0** | 200 ≤ 2.0 s 水位 | 0 | 0 | 5554（门控重试，帧零丢失） | `eof` 正常排空（exit 0） |

- 流式播放成立：112 s 音频全程连续实播、`process_cycles=439` 大 quanta 消费，播放期间 `wpctl` 可见 `diis_tts_playback_harness output_FL/FR > SN6140 Analog:playback_FL/FR [active]`（route 快照与 [raw/route-before-wpctl.txt](raw/p5-v8-e4/route-before-wpctl.txt) 记录治理现场）。
- 客户端计数：`received_audio_chunks=1888`、`received_audio_bytes=3,596,800`、`emitted_segment_done=30`、`received_error_events=0`、`dropped_stale_epoch_events=0`、`ignored_message_count=0`、客户端环 `ring_dropped=0`；服务子进程 pid 1043927 由 Provider 正常回收。
- 治理：默认路由跑前后一致、自建播放节点残留 0（[raw/route-after.txt](raw/p5-v8-e4/route-after.txt)）；未触碰 Sink 60 持久配置、Source 61、null-sink 73；无 sudo。
- 用户音量约 5%（既有用户设置，只读观测，未改写）：本用例判据不含主观听感项，出声链路由 harness 设备侧统计与路由观察证明。

## docs/21 首包与性能表（P1-8 补列）

`docs/21` §报告口径表 2 全列（声线 `ltvox-01`，子集 `base`，style 1，N=30，本轮实测）：

| 声线/子集 | first_audio_ms p50/p95 | service_first_chunk_ms p50/p95 | 实时 RTF 均值/p95 | 进程 PSS 峰值 | RSS HWM | 采样时长/条数 |
|---|---|---|---|---|---|---|
| ltvox-01 / base | **3.33 / 4.96 ms** | **3.21 / 4.85 ms** | **0.0092 / 0.0096**（rtf_mode=online_synth，p50=0.0091） | 服务 **5,187 kB**（harness 5,168 kB） | 服务 **8,412 kB**（harness 11,700 kB） | **112.08 s / 1,120 条**（100 ms 周期，`/proc` 只读） |

口径注记（如实披露，不冒充服务端内部打点）：

- `service_first_chunk_ms`：docs/21 定义为「服务收到 `tts.speak` 至首块 PCM 写入 ring」。服务侧逐段打点不在本文件所有权范围（`native/services/tts-ltvox/**` 归 fixer A），故按客户端可观测口径分解：`first_audio_ms −（speak→tts.speak_accepted 控制面 RTT）`，即扣除服务受理往返、余下含首块合成+写 ring+ring→客户端派发（亚毫秒级）。作为辅助诊断列（docs/21 明示非 001 主判据）使用，报告不把它声称为纯服务端耗时。
- RTF（在线）：`synth_span / audio_duration`，`synth_span = segment_done − speak − 受理 RTT`；段段串行、`segment_done` 随末块落 ring 即回，不含 1× 播放等待（docs/21 RTF 实时路径口径）。
- PSS/RSS HWM：100 ms 周期采样 `/proc/<pid>/smaps_rollup` Pss 峰值与 `/proc/<pid>/status` VmHWM（内核 RSS 高水位）；采样窗口自 open 后至进程回收前，覆盖整轮 112 s。

## 结论

`TEST-TTS-001`（E4）**PASS**（评审修复轮重跑，同一冻结阈值）：真引擎全链（LtVox + 真实服务客户端 + 事件流 + harness 物理实播）成立；30 样本 `first_audio_ms` p50=3.33 ms、p95=4.96 ms，满足 p95 ≤ 1.0 s 且有 >2 个数量级裕度；`docs/21` 首包与性能表必含列（`service_first_chunk_ms`、在线 RTF、服务 PSS 峰值/RSS HWM、采样时长/条数）本轮全部实测补齐（见上表口径注记）。原轮数值保留于 superseded 目录、判据以本轮为准。E3/Fake 数字未混入。矩阵与 `docs/11`、`scripts/_data.py` 状态同步回填（Frozen 口径注记随 Evidence 列）。
