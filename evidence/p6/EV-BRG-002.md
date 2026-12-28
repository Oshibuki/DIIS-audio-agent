# EV-BRG-002 TEST-BRG-002 Near-end Speech E4（目标机）—— PLANNED

> 文档版本 0.1.0 ｜ 状态：Planned ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与口径](#判据与口径) · [冻结与仪器](#冻结与仪器) · [已备交付](#已备交付) · [执行结果](#执行结果) · [重跑前提与命令](#重跑前提与命令) · [人工复核位](#人工复核位)

## 范围


工单 #79（P6-V10）`TEST-BRG-002`（E4，目标设备）：播放中人声插话 50 次（zh-barge 真插话 20 条 + 同批实录人声补足至 50，≥5 s 间隔），漏检率 ≤10% 且检测 p95 ≤300 ms（docs/11 Proposed 值已冻结）。

**结论：NOT RUN**。Phase A 只交付驱动、统计判定、阈值/样本量冻结、语料实录清单与 E3 合成数据单测；**尚未实录语料、未进行设备测量，本记录不填任何实测数字**。

## 判据与口径


- 判据原文（[docs/11](../../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)）：漏检率≤10%，检测 p95≤300 ms（Proposed）；预期结果「打断」。
- 执行口径（[docs/23](../../docs/23-BARGE-IN-TEST-SPECIFICATION.md) TEST-BRG-002 行 + Q7）：播放中人声插话 50 次；检测 Latency = 用户起声（外部回采起点）→ 门控进入 `CANDIDATE`（near_end 首次确认）；漏检 = 整句播完未进 `CANDIDATE`；报漏检数/50 与 p50/p95。
- 素材清单（入库于冻结文件 `v10.samples["BRG-002"].schedule`）：`barge-true-01..20:take01`（20）+ `barge-true-01..20:take02`（20）+ `barge-true-01..10:take03`（10）= 50 次同批人声实录；WAV 留持久盘不入库。
- 判定（[brg_e4_lib.py](../../scripts/acceptance/brg_e4_lib.py) `evaluate_002`）：50 条 schedule 逐一匹配且唯一、每条 trial 合法（AEC `apm`、起声前门控 `ARMED` 且 `CONVERGED`、外部回采观测到声学上升 ≥+3.0 dB、`pw-play` 退出 0、harness 正常静音收尾、账本恒等/游标稠密）、相邻插话间隔 ≥5 s；漏检 ≤5/50 且检测 p95 ≤300 ms 才 PASS。
- 起声与漏检口径（DEC-P6-009）：外部回采 10 ms 宽带 RMS 相对起声前 1 s 基线 p50 上升 ≥3.0 dB 的首帧为起声；候选帧 = 观测流首个 `state_after=CANDIDATE`；漏检窗口 = 整句结束（`pw-play` 退出标注）+350 ms 尾窗；声学未观测到的 trial 记为测量无效而非漏检，整体 FAIL。

## 冻结与仪器


- 阈值与样本量于 **2026-12-27T00:26:02+08:00** 冻结于 [brg-e4-freeze.json](brg-e4-freeze.json) `v10` 块（DEC-P6-008 / DEC-P6-009，先于任何 002 正式数据；漏检率 10% 与 p95 300 ms 未放宽）。
- 冻结值：50 次；最小间隔 5 s；`aec=apm`；`min_near_end_ms=150`；外部回采基线 1000 ms、声学出现增量 3.0 dB、尾窗 350 ms；外部回采通道=运行时查询 HDA capture source。
- 语料实录条件与命令见 [corpus/README.md](corpus/README.md)（物理 HDA 外放条件、同批同房间同采集链路、真人口述、禁用 TTS 合成；音频不入库）。

## 已备交付


- 驱动：`scripts/acceptance/brg-e4-driver.ts --case 002`（按冻结 schedule 读取持久盘 `takes.json` 校验 `manifest_kind=recorded`/sha256/时长，每 trial 独立 harness + AEC apm，READY 后等 `ARMED`，`pw-play` 播放 zh-barge-true clip，驱动标注 `onset_annotation_ns`/`clip_end_annotation_ns`，间隔强制 ≥5 s）；包装与运行隔离：`scripts/acceptance/brg-e4.sh --case 002 --corpus-root ... --takes ...`。
- 统计与判定：`scripts/acceptance/brg_e4.py --case 002` + `brg_e4_lib.py` `evaluate_002`/`_analyze_speech_trial`（独立重算声学起点、CANDIDATE 延迟、漏检、账本与 validity checks）；E3 合成数据单测 `tests/python/test_brg_e4_v10_stats.py`（50 检出 PASS、5 漏检 10% 边界 PASS、6 漏检 FAIL、p95 >300 ms FAIL、schedule 不符/缺条 FAIL、声学未观测/未 ARMED 判无效）。
- 负责人操作指引：[corpus/README.md](corpus/README.md)。

## 执行结果


**NOT RUN（Phase A）**。无语料实录、无 002 实测数据、无漏检率/延迟数字；不得用 E3 合成数据或 003 脉冲夹具代替 002。

## 重跑前提与命令


1. 完成 [corpus/README.md](corpus/README.md) 的语料实录（至少 40 条基础 + 002 补足 30 takes）并通过 `npm run eval:zh-barge:verify -- --takes <持久盘>/takes.json --audio-root <持久盘>`；设备空闲且默认 Sink 音量可测。
2. 正式命令：

```bash
scripts/acceptance/brg-e4.sh --case 002 \
  --freeze evidence/p6/brg-e4-freeze.json \
  --corpus-root "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge" \
  --takes "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge/takes.json" \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-002-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-002-<stamp>
```

3. 判定：漏检率 ≤10%（≤5/50）且检测 p95 ≤300 ms、50 条 trial 全有效；未达即如实 FAIL、不放宽阈值。负责人复核后回填本记录与 `lifecycle/P6/03`。

## 人工复核位


**待负责人复核**（Phase B 实测后）：负责人对全部漏检事件听外部回采 WAV 复核，其余按 ≥10%（含最慢延迟例）抽听并签名；确认漏检为真实未检出而非声学未送达；未签名前不得标 PASS。
