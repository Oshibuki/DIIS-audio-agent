# EV-BRG-003 TEST-BRG-003 AEC Unavailable E4（目标机）—— BLOCKED

> 文档版本 0.1.0 ｜ 状态：Blocked ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与口径](#判据与口径) · [已备交付](#已备交付) · [执行尝试（作废不记分）](#执行尝试作废不记分) · [阻塞原因](#阻塞原因) · [重跑前提与命令](#重跑前提与命令) · [人工复核位](#人工复核位)

## 范围


工单 #77（P6-V8）`TEST-BRG-003`（E4，目标设备）：关闭 AEC（引擎不加载 → `health=UNAVAILABLE`），外放播放中插话 20 次，自动打断=0；随后 Web 控制台与 CLI 双入口各验证显式停止一次（StopReceipt 返回且触发 fast-drain，按 008 口径复核静音点）。

**结论：BLOCKED**。未取得有效 E4 数字；本记录如实登记阻塞原因、作废轮次与重跑前提。E3 基础设施与测试见 [EV-BRG-HARNESS-001](EV-BRG-HARNESS-001.md)。另见 [EV-BRG-SIM-001](EV-BRG-SIM-001.md)（E3 软件仿真，非 E4；不改变本记录 BLOCKED 状态）。

## 判据与口径


- 判据原文（docs/11）：自动打断=0；显式停止有效。
- docs/23 口径：关闭 AEC（`UNAVAILABLE`），外放播放中插话 20 次；20 次门控输出 reason 计数（`AEC_UNAVAILABLE`）；随后 Web 控制台与 CLI 双入口各验证显式停止一次（三字段 StopReceipt + fast-drain 截流 + 外部回采静音点）。
- 夹具口径（DEC-P6-006）：每会话 20 次近端激励为脚本生成的 3 kHz 声学脉冲（250 ms、幅度 0.9）经同一物理默认 Sink 播放，由 HDA 外部回采（`alsa_input.pci-0000_03_00.6.analog-stereo`，运行时查询）确证到达麦端；非 zh-barge 真人口述（真人语料实录与 002 归 V10/P6.5）。声学窗口内门控观测须全部 `reason=AEC_UNAVAILABLE`、`interrupt=false`、`auto_stops=0`。

## 已备交付


- `native/audio-worker/cli/barge_in_harness.cpp`（`diis_barge_in_harness`）：真实 PipeWire Sink + 采集、截流、`PlaybackControl` UDS 控制面、可选真 APM（`--aec apm`）、`--aec off` 如实 `UNAVAILABLE`、外部回采逐帧 JSONL/WAV 与静音点确认；`READY` 要求外部回采实际观测到播放音（否则 `tone_not_observed` 失败，杜绝恒真数字）。
- `scripts/acceptance/brg-e4-driver.ts`（003 两会话：Web 控制台 HTTP `POST /api/stop` 与本地 CLI `src/playback/stop-cli.ts`；`pw-play` 3 kHz 夹具）、`brg-e4.py`/`brg_e4_lib.py`（独立复核：外部回采 3 kHz 声学确证、门控 reason 计数、回执/前沿/账本恒等、静音重算）、`brg-e4.sh`（设备空闲门 + Profile V 快照/还原 + 残留核对）。
- E3 测试：`diis_loopback_monitor_tests`、`tests/python/test_brg_e4_stats.py`、`tests/unit/stop-cli.test.ts` 全绿（见 EV-BRG-HARNESS-001）。

## 执行尝试（作废不记分）


| 轮次 | 时间 | 观测到的默认 Sink 用户音量（只读） | 结果 | 处置 |
|---|---|---|---|---|
| `formal-20261227-000638` | 00:06:38 | 0.07 → 0.03（运行中被外部下调） | web 会话在音量漂移前完成 20/20 夹具确证与门控 `AEC_UNAVAILABLE`；cli 会话中途音量下降后 3 kHz 声学确证退化；007/008 随后 `tone_not_observed` | **作废不记分**（环境漂移；且首版缓冲上限实现有播放抖动，已在修订冻结前修复） |
| `formal-20261227-001304` | 00:13:04 | 0.03 → 0.01（运行中被外部下调） | web 会话完成 20/20；cli 会话 `tone_not_observed`；007/008 中止 | **作废不记分**（环境漂移） |

两组尝试产物仅留在持久盘（basename `formal-20261227-000638`/`formal-20261227-001304`），不入验收表、不产生任何 PASS 数字；摘要见 [aborted-attempts.json](raw/brg-e4/aborted-attempts.json)。

## 阻塞原因


默认物理 Sink 用户音量被外部逐步下调（23:37 0.07 → 00:07 0.03 → 00:13 0.01；**DIIS 全程只读观测，未改写音量**；V4 已卸载 echo-cancel 且无竞争进程）。在音量 0.01（1%）时，外部 HDA 回采麦克风处 4 kHz 播放探测电平中位数 **−60.65 dBFS**（max −51.78），与静音底噪中位数 **−61.4 dBFS**（max −51.78）不可分——无法在物理边界可证伪地确认「播放中」与「物理静音」，不应制造不可证伪数字，故按 BLOCKED 收口。主 agent 裁决（2026-12-27）：不批准临时调高默认 Sink 音量；003 与 007/008 一并延后至 V10（#79）负责人时间窗，待确认当时音量档位后重跑。

## 重跑前提与命令


1. 设备空闲（无 echo-cancel 模块/竞争进程）且默认 Sink 音量处于可测档（先跑 calibration smoke 确认 4 kHz 探测与底噪可辨；若音量档变化则登记新 DEC 并更新 `evidence/p6/brg-e4-freeze.json`，时间戳先于正式数据）。
2. 运行：

```bash
scripts/acceptance/brg-e4.sh --case 003 \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-<stamp> \
  --freeze evidence/p6/brg-e4-freeze.json
```

3. 判据：两入口（web/cli）各 20/20 声学夹具确证、窗口内门控全部 `AEC_UNAVAILABLE` 且 `interrupt=false`、`auto_stops=0`、显式停止回执三字段完备且 fast-drain 静音点 + 账本恒等成立。当前冻结仪器见 [brg-e4-freeze.json](brg-e4-freeze.json)。

## 人工复核位


**待负责人复核**（V10 时间窗重跑后）：负责人按 docs/23 抽听外部回采 WAV、复核 20 个夹具窗口标注并签名；未签名前不得标 PASS。
