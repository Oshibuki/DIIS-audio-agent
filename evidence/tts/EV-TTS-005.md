# EV-TTS-005 TEST-TTS-002 暂存缓冲水位 E4 正式跑分（目标机，快/慢合成实播）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [操作步骤](#操作步骤) · [原始结果](#原始结果) · [结论](#结论)

## 范围

工单 #64（P5-V9）`TEST-TTS-002`（E4，目标设备）正式跑分记录：真 LtVox 引擎（pinned upstream `811d669`，`DIIS_BUILD_LTVOX_TTS=ON`）+ 真实 `src/tts/` 客户端逐段 `speak()`（P8 标准用法 `segment_id`+`revision:1`+`final:true`），事件流经长度前缀管道由 `diis_tts_playback_harness` 上采样组帧后经 2.0 s 逻辑水位背压门控提交 P3 `PlaybackController`/staging `FrameRing`，`pipewire_playback_sink`（`PW_DIRECTION_OUTPUT`）在物理默认 Sink（node.name 运行时查询）实播。判定按 DEC-P5-004 修订口径（`docs/11`/`_data.py` 冻结文本）：

- **每场景硬线**：`peak_staged_frames` ≤ 200 帧（≤2.0 s 逻辑水位）且 `ring_dropped` = 0；
- **快合成**（自然速度 ≥1x 实时、注入加速/多段连发使供大于求）：`underrun_frames` = 0 硬线；
- **慢合成**（受控 pace 0.5x 实时注入）：同样峰值 ≤200 与 `dropped`=0；欠载次数如实记录、**不设零判**。

不包含：`TEST-TTS-004` 前沿正式判据（同批 [EV-TTS-006](EV-TTS-006.md)）、005/007（归 #65）、音质/CER 结论。全部为 E4 真引擎数字，E3/沙箱与 Fake 引擎结果零混入（`e4_preflight` 强校验引擎、pin 与构建路径）。

三场景设计：`fast-single`（单段自然速度，本机引擎实测合成快于实时约百倍，事件到达即转发）；`fast-burst`（4 段独立 `segment_id` 背靠背入队、服务 FIFO worker 连续产出，供大于求贯穿全程）；`slow-paced`（2 段文本、TS 转发泵按 0.5x 实时受控节奏喂入 harness，供应刻意低于 1x 消费）。

## 环境

目标机（本机，见 [EV-ENV-001](../environment/EV-ENV-001.md) 与 [EV-TTS-003](EV-TTS-003.md) 口径）：Deepin 25 / 内核 6.18.63 / x86_64；node v24.18.0；PipeWire 1.6.4 / WirePlumber 0.5.14；物理默认 Sink `alsa_output.pci-0000_03_00.6.analog-stereo`（运行时 `pactl get-default-sink` 查询，无写死 ID；用户音量约 5%，既有设置只读观测未改写）。构建 `build/native-ltvox`（`-DDIIS_BUILD_MODEL_SERVICES=ON -DDIIS_BUILD_LTVOX_TTS=ON -DDIIS_BUILD_PIPEWIRE_BACKEND=ON`，上游 pin 于 preflight 复核一致）。跑前串行纪律：`pgrep` 并发音频/评估进程 0；1 s 负载快照 loadavg 1.70/2.06/2.29、可用内存约 5.6 GiB（[raw/preflight-002.txt](raw/p5-v9-e4/preflight-002.txt)）。测试文本取冻结评测集 `base` 子集（`corpus_sha256 f490f03b…d47d1a7c`）：fast-single `tts-base-012`；fast-burst `tts-base-001..004`；slow-paced `tts-base-005..006`；声线 `ltvox-01`、`style 1`、epoch 2、协商 16k/mono/s16le。

## 操作步骤

一键复现（在仓库根；Profile V 纪律内置于 wrapper）：

```bash
scripts/acceptance/tts-e4-002.sh          # 默认 --pace 0.5，产物落 evidence/tts/raw/p5-v9-e4/
```

每场景起独立真引擎 session + 独立 harness 实例（`--rate 16000 --channels 1`，`--stats/--ledger/--frontier-log` 落盘），三场景串行。慢合成场景注入点：TS 转发泵按「累计已供音频秒数 ÷ pace」的截止时刻投放 PCM 块（首块立即投放），泵侧记录 `supplied_audio_s`/`supply_span_s` 供机器复核注入有效。

## 原始结果

判定汇总（[raw/EV-TTS-005-verdict.json](raw/p5-v9-e4/EV-TTS-005-verdict.json)，23 项 checks 全真；驱动明细 [raw/EV-TTS-005-driver.json](raw/p5-v9-e4/EV-TTS-005-driver.json)）：

| 场景 | 供给 | chunks | submitted/output frames | **peak_staged** | **ring_dropped** | **underrun** | startup/tail zero | backpressure/retries | 前沿违例 | exit |
|---|---|---|---|---|---|---|---|---|---|---|
| fast-single（自然 ≥1x） | 5.64 s 音频瞬至 | 94 | 564 / 564 | **200** ≤200 | **0** | **0**（硬线） | 0 / 2 | 182 / 168 | 0 | `eof` 正常排空 |
| fast-burst（4 段连发） | 9.45 s 音频连续产出 | 159 | 945 / 945 | **200** ≤200 | **0** | **0**（硬线） | 0 / 5 | 365 / 336 | 0 | `eof` 正常排空 |
| slow-paced（0.5x 受控） | 6.64 s 音频供 13.28 s | 111 | 662 / 662 | **18** ≤200 | **0** | **676**（如实记录，不设零判） | 27 / 15 | 0 / 0 | 0 | `eof` 正常排空 |

- **缓冲有界且零丢弃（每场景硬线）**：快合成两场景峰值水位恒被门控压在逻辑水位线 200 帧（=2.0 s）处，`submit_retries` 168/336 次为门控重试——帧既不丢弃也不越线，物理环 256 帧的 drop-oldest 分支从未触达（`ring_dropped` 恒 0，客户端环 `ring_dropped` 亦恒 0）；慢合成场景峰值 18 帧远低于线且同样零丢弃。
- **快合成欠载=0（硬线）**：fast-single/fast-burst 播放期 `underrun_frames`=0，尾差仅 `tail_zero_frames` 2/5 帧（EOS 后流末补齐，分类单列不混称）。
- **慢合成欠载如实记录（DEC-P5-004）**：受控 0.5x 供应下设备以 1x 消费，播放期欠载 676 个 10 ms 单位（≈6.76 s 零填）如实入表，另 startup 填充 27 帧分级单列；verdict 对该值不设零判、只复核注入有效性（`supply_span_s 13.28 ≥ 1.7×supplied_audio_s 6.64`，实测比值 2.00 = 1/pace，注入精确生效）。
- 事件流完整性：4/4、1/1、2/2 段各自 `segment_done`，零 `error` 事件、零 speak 失败、零 stale/ignored 计数；harness 统计来自 native 测量接缝（PCM 管道 + 计数导出），逐帧账本 `ledger-*.jsonl`、前沿采样 `frontier-*.jsonl` 与 stats JSON 同目录落盘。
- 治理（ADR-017 Profile V）：默认 sink/source 跑前后一致（[raw/route-before-002-after.txt](raw/p5-v9-e4/route-before-002-after.txt)），自建播放节点残留 0（跑前计数 0，[raw/route-before-002-harness-nodes.txt](raw/p5-v9-e4/route-before-002-harness-nodes.txt)）；未触碰 Sink 60 持久配置、Source 61、null-sink 73；无 sudo。事件时间线 `events-*.jsonl` 入库；无 WAV/PCM 产物入 git。

## 结论

`TEST-TTS-002`（E4）**PASS**：真链路三场景下缓冲峰值均 ≤200 帧（≤2.0 s 逻辑水位）且 `dropped`=0；快合成（自然速度与多段连发注入加速两种形态）播放欠载=0 硬线成立；慢合成 0.5x 受控供应下欠载 676 帧如实记录、不设零判，符合 DEC-P5-004 修订口径与 `docs/21` §测试→证据映射 002 行要求。矩阵与 `docs/11` 状态同步回填。
