# EV-TTS-002 P5-V7 PipeWire 播放链路与背压/generation 底座目标机自测（E4，目标机）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [操作步骤](#操作步骤) · [原始结果](#原始结果) · [结论](#结论)

## 范围

工单 #62（P5-V7）的目标机播放能力自测：新增 native `pipewire_playback_sink`（`PW_DIRECTION_OUTPUT`，`media.category=Playback`，S16LE/2ch/48kHz，`pw_stream_set_active`）与无 PipeWire 依赖的播放驱动底座（`BackpressureSubmitter` 200 帧逻辑水位门控、`PlaybackSinkCore` generation 单调过滤 + 逐帧输出账本 + 前沿计数、`FrontierMonitor`），以及播放驱动 harness（叙述名 `diis-tts-playback-harness`，二进制 `diis_tts_playback_harness`，stdin 长度前缀 PCM 块 → 16k→48k 确定性上采样/mono→stereo → 提交器 → P3 `PlaybackController`/staging `FrameRing` → sink）。

不包含：`TEST-TTS-001..007` 任何正式 PASS（正式 E4 判据属 #63/#64/#65）；本记录仅证明能力底座与目标机真实出声链路。

## 环境

目标机（本机）：PipeWire 1.6.4 / WirePlumber 0.5.14；默认 Sink `alsa_output.pci-0000_03_00.6.analog-stereo`（node 60，「SN6140 Analog」，运行时 `pactl get-default-sink` 查询，未硬编码 ID；用户音量 ~2% 为既有用户设置，本测试不改写）；Source 61 与他人 null-sink 73 未触碰。构建：`build/native-pw`（`-DDIIS_BUILD_PIPEWIRE_BACKEND=ON`）。

目标机策略事实（重要勘误类观察）：WirePlumber 0.5.14 默认策略对 Playback 与 Record 流均会覆盖显式目标（`target.object` 属性、`node.target` 旧属性、`pw_stream_connect(remote_node=节点 id)` 三种文档机制全部实测被重路由到默认设备，`pw-play --target` / `pw-record --target` 可复现）。sink 仍按文档契约绑定（合规图生效）；自测脚本对**仅自己创建的流端口**用 `pw-link` 做重连以完成定向内容验证，默认路由与持久配置零改动。

## 操作步骤

```bash
npm run test:native:pipewire            # 目标机 ON 构建 + ctest（含 diis_playback_driver_tests）
npm run test:tts:playback:target        # scripts/acceptance/tts-playback-selftest.sh
```

脚本纪律（ADR-017 Profile V）：跑前 `pactl get-default-sink/-source` + `wpctl status` 快照；`trap cleanup EXIT` 仅在漂移时还原默认路由、按模块索引精确卸载自建 `diis-p5v7-sink`；跑后 `pw-cli ls Node` 断言自建节点残留=0。场景（每场景 4 s 16k mono 440/660/880 Hz 正弦经 stdin 喂入 harness）：

1. `nullsink`：快合成 burst，harness 流重连到自建 null-sink，从该 sink monitor 录制 `monitor-nullsink.wav` 做内容判定（自建 sink 单位音量；物理 sink 因用户音量 2% 其 monitor 采样低于噪声底，故内容度量走自建 sink）。
2. `burst`：同上，播到物理默认 Sink（出声路径）。
3. `paced`：1× 实时节奏喂入。
4. `switch`：A(1 s, gen 1)→B(4 s, gen 2) 段中切换，验证旧代帧在物理设备被过滤。
5. `stop`：EOF 后走终结性 `explicit_stop()` 路径（`--explicit-stop-on-eof`）。

## 原始结果

逐场景 harness 统计（完整 JSON：`raw/p5-v7-playback/stats-*.json`，逐帧账本 `ledger-*.jsonl`，前后对比 `pw-top-{before,during-*,after}.txt`、`wpctl-{before,during-*,after}.txt`，判定汇总 `selftest-summary.json`，verdict `PASS (P5-V7 capability self-test)`，failures 空）：

| 场景 | submitted/output frames | peak staged | ring dropped | underrun（进行中） | startup/tail zero | backpressure | stale discarded | frontier violations |
|---|---|---|---|---|---|---|---|---|
| nullsink（burst→自建 sink） | 400 / 400 | 200 | 0 | 0 | 0 / 12 | 91 | 0 | 0 |
| burst（物理 Sink 出声） | 400 / 400 | 200 | 0 | 0 | 0 / 12 | 92 | 0 | 0 |
| paced（1× 喂入） | 400 / 400 | 34 | 0 | 10（如实记录，不设零判） | 18 / 11 | 0 | 0 | 0 |
| switch（A→B 代切换） | 500 / 401 | 200 | 0 | 0 | 7 / 5 | 91 | 99 | 0 |
| stop（终结 explicit_stop） | 400 / 400 | 200 | 0 | 0 | 27 / 12 | 104 | 0 | 0 |

- 背压：快合成（burst/nullsink/stop，秒级喂完 4 s 音频）期间 `peak_staged_frames` 恒 200 ≤ 逻辑水位 2.0 s，`ring_dropped` 恒 0（`submit_retries` 83–96 次为门控重试，帧零丢失）；物理环 256 帧的 drop-oldest 分支从未触达。
- generation 过滤（真机）：switch 场景 99 帧 A 代残留被丢弃、零进入 `pw_stream`；`generation_bumps=1`；账本中无 gen-1 行出现在末次 gen-2 之后。
- 前沿：`submitted_samples ≥ consumed_samples`、两者单调，每场景 357–787 次采样违例 0。
- 终结停止（真机）：Stop Accepted 时点记录 `stop_accepted_ns=107997162342939`，`staged_at_stop=193` 帧全部在停止后继续物理排空播出（`emitted_after_stop=193`），统计 `physical_silence_claimed=false`——Stop Accepted ≠ Physical Silence 的作废语义按实记录（此后该控制器拒绝新 `submit`，CI 测试断言）。
- 内容判定（自建 sink monitor，`monitor-nullsink.wav`，二进制不入库）：单声道 Goertzel 探针 440 Hz 主峰功率 / 离带基线 = **182.2×**，RMS 0.26626，时长 3.7 s——harness 产出的 48k/2ch 帧序列内容确为送入音调、满量到达设备。
- 物理出声路径：`wpctl-during-burst.txt` 显示本测试流 `diis_tts_playback_harness output_FL/FR > SN6140 Analog:playback_FL/FR [active]`（默认物理 Sink node 60），设备以 ~240 ms 大 quanta 实时消费 400 帧（`process_cycles` 16–17/4.1 s）；`pw-top-during-*.txt` 含活动流计时。扬声器可闻复核受既有用户音量 ~2% 限制，正式听测随 #63-65 E4 跑分执行。
- 治理：默认 sink/source 跑前跑后一致（`default_route_unchanged=true`）；跑后 `diis-tts-playback`/`diis-p5v7` 节点残留 0；Source 61 与 null-sink 73 零触碰。

CI（无 PipeWire）：`ctest` 新增 `diis_playback_driver_tests` 10 例全绿（水位/超时/停止唤醒、generation 过滤与同帧重放判定稳定、零填三分级、前沿违例检测、头部字段与常量基线）；`npm run test:native` 9 例（含 P3 既有 `diis_playback_tests`/`diis_frame_ring_tests`/`diis_audio_core_tests`）零回归。

## 结论

issue-62 Acceptance 6 条逐条成立：背压（✓ ≤200 持续、dropped 恒 0、欠载如实）、generation 过滤（✓ CI + 真机 99 帧零输出、重放判定幂等）、目标机自测出声（✓ 物理 Sink 实时链路 + 自建 sink monitor 内容 182× 主峰，听测复核归 #63-65）、Profile V 节点治理（✓ 快照/trap/仅自建节点/残留 0/未碰 60·61·73）、CI 无 PipeWire 单测（✓ 10 例）、P3 既有播放测试零回归（✓）。

可信度：本机真实执行、原始输出与逐帧账本落盘；E4 等级限于「本机即目标机」事实；不宣称任何 `TEST-TTS-*` 正式 PASS。
