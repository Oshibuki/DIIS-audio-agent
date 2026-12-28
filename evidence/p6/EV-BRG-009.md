# EV-BRG-009 TEST-BRG-009 False Interruption Rate E4（目标机）—— PLANNED

> 文档版本 0.1.0 ｜ 状态：Planned ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与口径](#判据与口径) · [冻结与仪器](#冻结与仪器) · [已备交付](#已备交付) · [执行结果](#执行结果) · [重跑前提与命令](#重跑前提与命令) · [人工复核位](#人工复核位)

## 范围


工单 #79（P6-V10）`TEST-BRG-009`（E4，目标设备）：≥2 h 连续播放 + 干扰语料循环（zh-barge 非语音 10 条 + 背景人声 10 条，同批实录、不入库），全程无真插话；报告次数/小时与样本量（统计报告项，无 PASS 阈值）。

**结论：NOT RUN**。Phase A 只交付驱动、统计报告判定、样本量/报告格式冻结与 E3 合成数据单测；**尚未实录语料、未进行 ≥2 h 设备测量，本记录不填任何实测数字**。

## 判据与口径


- 判据原文（[docs/11](../../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)）：报告次数/小时与样本量（统计报告项）。
- 执行口径（[docs/23](../../docs/23-BARGE-IN-TEST-SPECIFICATION.md) TEST-BRG-009 行 + Q7/Q10）：≥2 h 连续播放 + 干扰语料循环（`barge-nonvoice` 10 + `barge-bg` 10，take01 同批实录）；全程无真插话；按 30 min 分段报 `{interrupt 次数、reason 分布、播放段数、干扰循环圈数}` + 总次数/小时与总样本量（播放小时数、循环圈数）；与 001 独立不混。
- 判定（[brg_e4_lib.py](../../scripts/acceptance/brg_e4_lib.py) `evaluate_009`）：**无 PASS 阈值**（`report_only=true`、`pass_threshold=null`）；报告完整性检查 = 有效播放 ≥7200 s、各段 AEC 收敛/观测/账本恒等有效、20 条干扰条目全覆盖（subset 仅非语音/背景人声）、干扰循环整圈 ≥1、无 `barge-true` 条目；输出 JSON 含 4×30 min 分段、`total_interrupts`、`interrupts_per_hour`、`reason_counts`、`loop_rounds`、`clips_played`、`playback_hours` 与 `interrupt_events`；`verdict=REPORT` 表示报告完整（不等于 PASS）。

## 冻结与仪器


- 报告格式与样本量于 **2026-12-27T00:26:02+08:00** 冻结于 [brg-e4-freeze.json](brg-e4-freeze.json) `v10` 块（DEC-P6-008 / DEC-P6-009，先于任何 009 正式数据）。
- 冻结值：`min_playback_seconds=7200`（≥2 h）；`bin_seconds=1800`（30 min 分段）；干扰 `barge-nonvoice`+`barge-bg` 共 20 条 take01 循环（间隔 2 s）；`min_loop_rounds=1`；`aec=apm`；无 PASS 阈值。
- 长时原始产物（回采 WAV/JSONL、账本、观测）留持久盘不入 git，磁盘预算约 2 GB（见 [corpus/README.md](corpus/README.md)）。

## 已备交付


- 驱动：`scripts/acceptance/brg-e4-driver.ts --case 009`（连续 `apm` 播放，循环 `pw-play` 20 条干扰 clip，自动打断则新进程重启播放段续计至 ≥7200 s，逐 clip/段记录时钟与文件）；包装与运行隔离：`scripts/acceptance/brg-e4.sh --case 009 --corpus-root ... --takes ...`。
- 统计与判定：`scripts/acceptance/brg_e4.py --case 009` + `brg_e4_lib.py` `evaluate_009`（流式 obs/ledger 审计适配长时轮，独立重算分段/次数/小时/样本量）；E3 合成数据单测 `tests/python/test_brg_e4_v10_stats.py`（2 h 分段与样本量、短轮/含真插话条目判不完整）。
- 负责人操作指引：[corpus/README.md](corpus/README.md)。

## 执行结果


**NOT RUN（Phase A）**。无 ≥2 h 实测数据、无次数/小时或样本量数字；不得用短时 smoke 或 E3 合成数据代替。

## 重跑前提与命令


1. 完成 [corpus/README.md](corpus/README.md) 语料实录（至少 nonvoice 10 + bg 10 take01）并校验通过；设备空闲、默认 Sink 音量可测；预留 ≥2 h 独占时间窗与 ~2 GB 持久盘空间。
2. 正式命令：

```bash
scripts/acceptance/brg-e4.sh --case 009 \
  --freeze evidence/p6/brg-e4-freeze.json \
  --corpus-root "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge" \
  --takes "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge/takes.json" \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-009-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-009-<stamp>
```

3. 产出：`verdict=REPORT` 且 `report_complete=true` 即报告完整；数据入 OQ-11 观测值与误触发/延迟报告（docs/23 报告口径），不标 PASS 阈值。负责人复核后回填本记录与 `lifecycle/P6/03`。

## 人工复核位


**待负责人复核**（Phase B 实测后）：负责人对全部 `interrupt` 事件听回采录音复核，干扰片段按 ≥10% 抽听并签名；未签名前不得关闭 OQ-11 或宣称 009 报告完成。
