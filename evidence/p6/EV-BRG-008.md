# EV-BRG-008 TEST-BRG-008 Physical Silence E4（目标机）—— BLOCKED

> 文档版本 0.1.0 ｜ 状态：Blocked ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与口径](#判据与口径) · [冻结与仪器](#冻结与仪器) · [已备交付](#已备交付) · [执行尝试（作废不记分）](#执行尝试作废不记分) · [阻塞原因](#阻塞原因) · [重跑前提与命令](#重跑前提与命令) · [人工复核位](#人工复核位)

## 范围


工单 #77（P6-V8）`TEST-BRG-008`（E4，目标设备）：截流（fast-drain）启用后，与 007 同批 ≥30 次 stop，外部回采通道全程录制；Physical Silence Latency = `accepted_ns` → 外部回采静音点（RMS 低于冻结阈值且持续 ≥50 ms）；accepted 与静音**分别记录**；附 `discarded_unwritten`/`drain_zero_frames` 计数与恒等式 `submitted=账本+discarded_stale+discarded_unwritten` 核对（违例=0）；p95≤250 ms。

**结论：BLOCKED**。未取得有效 E4 数字；本记录如实登记阻塞原因、作废轮次与重跑前提。E3 基础设施与测试见 [EV-BRG-HARNESS-001](EV-BRG-HARNESS-001.md)。另见 [EV-BRG-SIM-001](EV-BRG-SIM-001.md)（E3 软件仿真，非真人 E4；不改变本记录 BLOCKED 状态）。

## 判据与口径


- 判据原文（docs/11）：p95≤250 ms（Proposed）；与 accepted 分别记录。
- docs/23 口径：外部回采通道 = 目标机 HDA 采集流（`alsa_input.pci-0000_03_00.6.analog-stereo`，运行时查询）录制外放输出，逐 10 ms 帧计算电平；静音判定点 = 低于冻结阈值且持续 ≥50 ms。本机物理 Sink 用户音量低且 HDA 采集带环境底噪，故按 DEC-P6-005 冻结为「4 kHz 播放探测频率的 Hann 窗 Goertzel 电平 dBFS」作为外部回采 RMS 度量（宽带 RMS 同步记录但不作判定量），阈值 −54.0 dBFS、保持 5 帧；确认帧（满足 50 ms 保持时）为保守判定点，同时记录 onset；`accepted_ns` 与 `observed_ns` 分别记录。
- 同批：与 007 同一批 ≥30 次 stop（低/中/高 staging 水位各 10 次）；阈值 250 ms 按 docs/23 Q10 Proposed 值冻结、不放宽。

## 冻结与仪器


- 冻结文件：`evidence/p6/brg-e4-freeze.json`（DEC-P6-005 修订 2，`recorded_at=2026-12-27T00:12:48+08:00`，先于正式数据）。
- calibration probe（`probe4k-20261227-001234`，**不计分**）：外部回采 4 kHz 播放音 −48.09..−47.22 dBFS，静音底噪 max −60.72 dBFS；stop 静音 onset 103.24..121.36 ms / confirmed 146.02..163.99 ms；`discarded_unwritten`/`drain_zero_frames` 计数与账本恒等成立（[calibration summary](raw/brg-e4/calibration/probe4k-20261227-001234-summary.json)）。
- fast-drain 实现：`PlaybackDrainGate::trigger(accepted_ns)` + `PipeWirePlaybackSink::trigger_cutoff()`；harness 以 `max_buffer_bytes=4096`（一个 1024 样本量子，逐 buffer 填满量子）约束预排队，避免 48 KB 默认 pw_buffer 造成约 272 ms 物理静音（DEC-P6-007）；P5 默认（0）行为不变。

## 已备交付


- `LoopbackSilenceMonitor`（`core/loopback_silence_monitor.*`，PipeWire-free）：`tone_band_dbfs`（Hann 窗 Goertzel）+ 连续 5 帧低于阈值确认；harness READY 要求外部回采先观测到播放音；`control.record_physical_silence(observed_ns,"external_loopback",gate,core,submitted)` 独立记录并引用 V5 截流计数与账本恒等；driver/analyzer 独立重算静音点并核对 `observed_ns`。
- E3 测试：`diis_loopback_monitor_tests` 7 例、`tests/python/test_brg_e4_stats.py` 7 例（含阈值 250 ms > 线失败分支）、`tests/unit/stop-cli.test.ts` 2 例；见 EV-BRG-HARNESS-001。

## 执行尝试（作废不记分）


| 轮次 | 时间 | 观测到的默认 Sink 用户音量（只读） | 结果 | 处置 |
|---|---|---|---|---|
| `formal-20261227-000638` | 00:06:38 | 0.07 → 0.03（外部下调） | 007/008 试次 `tone_not_observed` | **作废不记分** |
| `formal-20261227-001304` | 00:13:04 | 0.03 → 0.01（外部下调） | 试次 2 次后 `tone_not_observed`，中止 | **作废不记分** |

**不存在可引用的 008 p50/p95 数字。** 摘要见 [aborted-attempts.json](raw/brg-e4/aborted-attempts.json)。

## 阻塞原因


默认物理 Sink 用户音量被外部逐步下调至 0.01（1%；DIIS 全程只读、未改写；主 agent 裁决不批准临时调高）。音量 0.01 时外部 HDA 回采 4 kHz 播放探测中位数 −60.65 dBFS（max −51.78）与静音底噪中位数 −61.4 dBFS（max −51.78）不可分：既无法确证「stop 前播放音存在」，也无法把「stop 后静音」与持续环境电平区分，外部回采静音点在物理边界不可证伪。与 003/007 一并延后至 V10（#79）负责人时间窗。

## 重跑前提与命令


1. 设备空闲且默认 Sink 音量处于可测档；先跑 calibration smoke 确认 4 kHz 探测/底噪裕量与静音点；若音量档变化则登记新 DEC 并更新 freeze（时间戳先于正式数据）。
2. 正式 007/008 同批：

```bash
scripts/acceptance/brg-e4.sh --case 007-008 \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-<stamp> \
  --freeze evidence/p6/brg-e4-freeze.json
```

3. 判据：p95(accepted→外部回采静音确认点) ≤ 250 ms、accepted/静音分别记录、`discarded_unwritten`/`drain_zero_frames` 计数与账本恒等违例=0；未达即如实 FAIL，不放宽阈值。

## 人工复核位


**待负责人复核**（V10 时间窗重跑后）：负责人按 docs/23 抽听 WAV 复核 stop→静音并签名；未签名前不得标 PASS。
