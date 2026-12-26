# EV-TTS-003 TEST-TTS-001 首包延迟 E4 正式跑分（目标机，真引擎全链实播）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [阈值冻结](#阈值冻结) · [环境](#环境) · [操作步骤](#操作步骤) · [原始结果](#原始结果) · [结论](#结论)

## 范围

工单 #63（P5-V8）`TEST-TTS-001`（E4，目标设备）正式跑分记录：真 LtVox 引擎（pinned upstream `811d669`，`DIIS_BUILD_LTVOX_TTS=ON` 构建）+ 真实 `src/tts/` 服务客户端逐段 `speak()` 中文文本，事件流经长度前缀二进制管道实时转发 `diis_tts_playback_harness`（native 播放驱动）→ P3 `PlaybackController`/`FrameRing` → `pipewire_playback_sink`（`PW_DIRECTION_OUTPUT`）在物理默认 Sink（node.name 运行时查询）实播。统计 `first_audio_ms`（自 TS 调用 `speak` 起至收到该段首个非空 `TtsEvent.audio`，`docs/21` §指标定义）p50/p95，对照冻结阈值 p95 ≤ 1.0 s 判定。样本 N=30（≥20），文本取冻结评测集 `base` 子集全部 30 条（`corpus_sha256 f490f03b…d47d1a7c`，P8 标准用法：每段独立 `segment_id` + `revision:1` + `final:true`）。

不包含：`TEST-TTS-002/004` 正式判据（归 #64）、005/007（归 #64/#65）、音质/CER 结论。全部为 E4 真引擎数字，沙箱（E3）与 Fake 引擎结果零混入（`e4_preflight` 强校验引擎与构建路径）。

测量口径（重要）：单 session 内逐段 speak，前段 `segment_done` 送达后才发起下一段——每个测量时刻引擎处于空闲起步态，`first_audio_ms` 反映服务/引擎出包响应而非队列排队；播放转发改经内存队列与设备 1× 消费解耦（harness 侧保留 2.0 s 逻辑水位门控与真实背压），避免播放节奏污染首包测量。播放链路完整性由 harness 统计独立证明（见原始结果）。

## 阈值冻结

依 DEC-P5-005，正式跑分前一次性冻结（Proposed → 生效），跑分后禁止放宽：

- 冻结记录：[raw/threshold-freeze.json](raw/p5-v8-e4/threshold-freeze.json)，`frozen_at = 2026-12-26T14:22:47+08:00`
- 冻结值：**p95(first_audio_ms) ≤ 1.0 s**（保留 Proposed 值原样，未调整）
- 依据：首轮 smoke（N=6，`build/` 下临时目录，非正式样本、不入库、不计入统计）观测 p95=3.6 ms，量级与 Proposed 阈值一致，无需一次性调整
- 正式跑分开始时间：`2026-12-26T14:23:15+08:00`（driver `run_started_at`，晚于冻结 28 s）
- 同步登记：`lifecycle/P5/04-DEVIATIONS-AND-DECISIONS.md` DEC-P5-007

## 环境

目标机（本机，见 [EV-ENV-001](../environment/EV-ENV-001.md) 与 [EV-TTS-001](EV-TTS-001.md) 口径）：Deepin 25 / 内核 6.18.63 / x86_64；node v24.18.0；PipeWire 1.6.4 / WirePlumber 0.5.14；物理默认 Sink `alsa_output.pci-0000_03_00.6.analog-stereo`（运行时 `pactl get-default-sink` 查询，无写死 ID）。构建目录 `build/native-ltvox`（`-DDIIS_BUILD_MODEL_SERVICES=ON -DDIIS_BUILD_LTVOX_TTS=ON -DDIIS_BUILD_PIPEWIRE_BACKEND=ON`，上游 pin 在 preflight 复核一致）。跑前串行纪律检查：`pgrep` 并发音频/评估进程 0；1 s 负载快照 loadavg 2.47/2.20/2.39、可用内存 6.0 GiB（[raw/preflight.txt](raw/p5-v8-e4/preflight.txt)）。

## 操作步骤

一键复现（在仓库根；Profile V 纪律内置于 wrapper）：

```bash
scripts/acceptance/tts-e4-001.sh
# = tts-e4-preflight.sh（自检+并发检查+负载快照+路由快照/trap 安装）
# + node --experimental-strip-types scripts/acceptance/tts-e4-driver.ts --test 001 ...
# + .venv/bin/python scripts/acceptance/tts-e4-stats.py --test 001 ...
```

driver 行为：spawn harness（`--rate 16000 --channels 1`，`--stats/--ledger` 落盘）→ `TtsServiceProvider`（engine `ltvox`，voice `ltvox-01`，style 1）open 16k/mono/s16le session（epoch 2）→ 30 段逐段 speak 并等待各自 `segment_done` → 每个非空 `audio` 事件写 `{u32 pcm_bytes, u32 generation=1}+payload` 到 harness stdin → `end()` 排空后 harness 走 EOF 自然播完（无 `explicit_stop`，无自动重播）。

## 原始结果

判定汇总（[raw/EV-TTS-003-verdict.json](raw/p5-v8-e4/EV-TTS-003-verdict.json)，12 项 checks 全真）：

| 指标 | 值 |
|---|---|
| 样本数 N | **30**（全部完整，0 缺样、0 error 事件、0 speak 失败） |
| first_audio_ms p50 | **3.3 ms** |
| first_audio_ms p95 | **5.22 ms**（线性插值法，同 numpy 默认） |
| min / max | 2.25 / 5.58 ms |
| 冻结阈值 | p95 ≤ 1000 ms（生效，未放宽） |
| 判定 | **PASS** |

逐段样本、全部 30 个排序值与客户端计数在 verdict/driver JSON：[raw/EV-TTS-003-driver.json](raw/p5-v8-e4/EV-TTS-003-driver.json)（samples 明细）、[raw/EV-TTS-003-verdict.json](raw/p5-v8-e4/EV-TTS-003-verdict.json)（sorted_ms 全列表）。逐事件时间线 [raw/events-tts001.jsonl](raw/p5-v8-e4/events-tts001.jsonl)（1888 audio + 30 segment_done；harness 逐帧账本 `ledger-tts001.jsonl` 不入库，`.gitignore` 覆盖）。

播放链路（harness stats，[raw/stats-tts001.json](raw/p5-v8-e4/stats-tts001.json)）：

| chunks | output_frames | 播放秒数 | ring_dropped | peak_staged | underrun | 前沿违例 | backpressure | exit |
|---|---|---|---|---|---|---|---|---|
| 1888 | 11,240（≈112.4 s 48k/2ch 帧，与送播 3,596,800 B/16k 吻合） | 112.2 | **0** | 200 ≤ 2.0 s 水位 | 0 | 0 | 5586（门控重试，帧零丢失） | `eof` 正常排空（exit 0） |

- 流式播放成立：112 s 音频全程连续实播、`process_cycles=439` 大 quanta 消费，播放期间 `wpctl` 可见 `diis_tts_playback_harness output_FL/FR > SN6140 Analog:playback_FL/FR [active]`（route 快照与 [raw/route-before-wpctl.txt](raw/p5-v8-e4/route-before-wpctl.txt) 记录治理现场）。
- 客户端计数：`received_audio_chunks=1888`、`received_audio_bytes=3,596,800`、`emitted_segment_done=30`、`received_error_events=0`、`dropped_stale_epoch_events=0`、`ignored_message_count=0`、客户端环 `ring_dropped=0`；服务子进程 pid 938738 由 Provider 正常回收。
- 治理：默认路由跑前后一致、自建播放节点残留 0（[raw/route-after.txt](raw/p5-v8-e4/route-after.txt)）；未触碰 Sink 60 持久配置、Source 61、null-sink 73；无 sudo。
- 用户音量约 5%（既有用户设置，只读观测，未改写）：本用例判据不含主观听感项，出声链路由 harness 设备侧统计与路由观察证明。

## 结论

`TEST-TTS-001`（E4）**PASS**：真引擎全链（LtVox + 真实服务客户端 + 事件流 + harness 物理实播）成立；30 样本 `first_audio_ms` p50=3.3 ms、p95=5.22 ms，满足冻结阈值 p95 ≤ 1.0 s 且有 >2 个数量级裕度；阈值冻结记录先于跑分 28 s 落盘，跑分后无任何放宽。E3/Fake 数字未混入。矩阵与 `docs/11`、`scripts/_data.py` 状态同步回填（Frozen 口径注记随 Evidence 列）。
