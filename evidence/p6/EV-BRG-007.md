# EV-BRG-007 TEST-BRG-007 Stop Accepted E4（目标机）—— BLOCKED

> 文档版本 0.1.0 ｜ 状态：Blocked ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与口径](#判据与口径) · [冻结与仪器](#冻结与仪器) · [已备交付](#已备交付) · [执行尝试（作废不记分）](#执行尝试作废不记分) · [阻塞原因](#阻塞原因) · [重跑前提与命令](#重跑前提与命令) · [人工复核位](#人工复核位)

## 范围


工单 #77（P6-V8）`TEST-BRG-007`（E4，目标设备）：播放中发 stop ≥30 次，分布于低/中/高 staging 水位各 ≥10 次；Stop Accepted Latency = 控制通道发出命令时刻 → `StopReceipt.accepted_ns`（同一单调时钟）；回执字段完备性（含 `submitted_frontier` 与账本末行 `end_sample` 核对）=100%；p95≤50 ms。

**结论：BLOCKED**。未取得有效 E4 数字；本记录如实登记阻塞原因、作废轮次与重跑前提。E3 基础设施与测试见 [EV-BRG-HARNESS-001](EV-BRG-HARNESS-001.md)。另见 [EV-BRG-SIM-001](EV-BRG-SIM-001.md)（E3 软件仿真，非 E4；不改变本记录 BLOCKED 状态）。

## 判据与口径


- 判据原文（docs/11）：p95≤50 ms（Proposed）；回执含前沿。
- docs/23 口径：≥30 次 stop，低/中/高 staging 水位各 ≥10 次；控制通道（Web 控制台或 CLI，来源 `non_voice_confirmation`）；`sent_ns`（Node `process.hrtime` / CLOCK_MONOTONIC）→ `StopReceipt.accepted_ns`（C++ `steady_clock` / CLOCK_MONOTONIC）同一时钟；三字段回执完备性 + `submitted_frontier` = 账本末行 `end_sample`；报 p50/p95。
- 本轮冻结：阈值 50 ms 按 docs/23 Q10 Proposed 值冻结、不放宽（DEC-P6-005 / `brg-e4-freeze.json`）；水位 low/mid/high prime = 40/110/195 帧，各 10 次，共 30 次；007/008 同批 stop（同一批 30 次，外部回采全程录制）。

## 冻结与仪器


- 冻结阈值与仪器：`evidence/p6/brg-e4-freeze.json`（DEC-P6-005，修订 2，`recorded_at=2026-12-27T00:12:48+08:00`，先于正式数据）；播放探测 4 kHz / 0.9；外部回采静音阈值 −54.0 dBFS、保持 50 ms（5 帧，确认帧为保守点，同时记录 onset）；007 p95 线 50 ms、008 p95 线 250 ms 均未放宽。
- calibration probe（`probe4k-20261227-001234`，**不计分**）：外部回采 4 kHz 播放音 −48.09..−47.22 dBFS，静音底噪 max −60.72 dBFS；stop 静音 onset 103.24..121.36 ms / confirmed 146.02..163.99 ms（见 [calibration summary](raw/brg-e4/calibration/probe4k-20261227-001234-summary.json)）。
- sink 快排空：harness 启用 `PlaybackSinkCore` cutoff 与 `max_buffer_bytes=4096`（一个 1024 样本量子；默认 P5 行为保持 `0` 不变），避免 48 KB 预排队导致约 272 ms 物理静音（DEC-P6-007）。

## 已备交付


- `diis_barge_in_harness` prime 水位模式、`PlaybackControl::accept_stop` 三字段回执、`PlaybackDrainGate`/`trigger_cutoff` fast-drain、账本逐行写出 + cutoff summary 行；`scripts/acceptance/brg-e4-driver.ts` 每 trial 独立进程、`READY` 要求外部回采观测到播放音、`PlaybackControlClient` 发 stop 并记录 `sent_ns`/`received_ns`；`brg_e4_lib.py` 独立核对回执/前沿/账本/静音重算；`brg-e4.sh` 设备空闲门 + Profile V 快照/还原 + 残留核对。
- E3 测试：`diis_loopback_monitor_tests` 7 例、`tests/python/test_brg_e4_stats.py` 7 例、`tests/unit/stop-cli.test.ts` 2 例（PASS/FAIL 分支均覆盖，见 EV-BRG-HARNESS-001）。

## 执行尝试（作废不记分）


| 轮次 | 时间 | 观测到的默认 Sink 用户音量（只读） | 结果 | 处置 |
|---|---|---|---|---|
| `formal-20261227-000638` | 00:06:38 | 0.07 → 0.03（外部下调） | 003 期间音量漂移；007/008 试次 `tone_not_observed` | **作废不记分**（环境漂移；首版缓冲实现抖动已修复） |
| `formal-20261227-001304` | 00:13:04 | 0.03 → 0.01（外部下调） | 试次 2 次后 `tone_not_observed`，中止 | **作废不记分**（环境漂移） |

产物仅留持久盘，不入验收表；摘要见 [aborted-attempts.json](raw/brg-e4/aborted-attempts.json)。**不存在可引用的 007 p50/p95 数字。**

## 阻塞原因


默认物理 Sink 用户音量被外部逐步下调至 0.01（1%；DIIS 全程只读、未改写；主 agent 裁决不批准临时调高）。音量 0.01 时外部 HDA 回采 4 kHz 播放探测中位数 −60.65 dBFS 与静音底噪 −61.4 dBFS 不可分，`READY` 无法在物理边界可证伪地确证播放音，故 30 次同批 stop 无法取得有效测量。与 003/008 一并延后至 V10（#79）负责人时间窗。

## 重跑前提与命令


1. 设备空闲且默认 Sink 音量处于可测档；先跑 calibration smoke（`scripts/acceptance/brg-e4.sh --case smoke ... --freeze <新的标定/冻结文件>`）确认 4 kHz 探测与底噪可辨；若音量档变化则登记新 DEC 并更新 freeze（时间戳先于正式数据）。
2. 正式 007/008 同批（≥30 次、三档水位各 ≥10）：

```bash
scripts/acceptance/brg-e4.sh --case 007-008 \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-<stamp> \
  --freeze evidence/p6/brg-e4-freeze.json
```

3. 判据：p95(stop accepted) ≤ 50 ms、回执完备性 100%、账本恒等违例 0、三档水位各 ≥10 次；未达即如实 FAIL，不放宽阈值。

## 人工复核位


**待负责人复核**（V10 时间窗重跑后）：负责人按 docs/23 抽听外部回采 WAV 并签名；未签名前不得标 PASS。
