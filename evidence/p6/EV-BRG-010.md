# EV-BRG-010 TEST-BRG-010 Missed Interruption Rate E4（目标机）—— PLANNED

> 文档版本 0.1.0 ｜ 状态：Planned ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与口径](#判据与口径) · [冻结与仪器](#冻结与仪器) · [已备交付](#已备交付) · [执行结果](#执行结果) · [重跑前提与命令](#重跑前提与命令) · [人工复核位](#人工复核位)

## 范围


工单 #79（P6-V10）`TEST-BRG-010`（E4，目标设备）：3 音量 × 2 距离 × 10 句 = 60 次插话矩阵（10 句取 zh-barge 真插话句；音量低/中/高档以声级计 dB 值登记，距离 0.5 m / 2 m）；报告漏检/总数与分档漏检率（统计报告项，无 PASS 阈值）。

**结论：NOT RUN**。Phase A 只交付驱动、统计报告判定、矩阵/报告格式与样本量冻结与 E3 合成数据单测；**尚未实录语料、未进行设备测量，本记录不填任何实测数字**。

## 判据与口径


- 判据原文（[docs/11](../../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)）：报告漏检/总数（统计报告项）。
- 执行口径（[docs/23](../../docs/23-BARGE-IN-TEST-SPECIFICATION.md) TEST-BRG-010 行 + Q7/Q9/Q10）：3 音量（low/medium/high，声级计 dB 值登记）× 2 距离（0.5 m / 2.0 m）× 10 句 = 60 格；10 句取 zh-barge 真插话句 `barge-true-01,03,05,08,10,12,13,15,17,20`（短句/整句覆盖）；每格一次插话，报 60 格矩阵（句 id、音量档、距离、是否检出、检测延迟 ms）+ 漏检/60 与分档漏检率。
- 素材映射（冻结文件 `v10.samples["BRG-010"].conditions`）：每句 6 个条件 take（`low-0p5`/`low-2`/`med-0p5`/`med-2`/`high-0p5`/`high-2`），由 `zh-barge-record.py` 同批按 `--volume low|medium|high --distance 0.5|2.0` 实录；WAV 留持久盘不入库；6 条件声级计 dB SPL 由负责人写入 `--spl-json`。
- 判定（[brg_e4_lib.py](../../scripts/acceptance/brg_e4_lib.py) `evaluate_010`）：**无 PASS 阈值**（`report_only=true`、`pass_threshold=null`）；报告完整性检查 = 60 格矩阵与冻结集合逐一匹配、每格 trial 合法（AEC apm、起声前 ARMED/CONVERGED、外部回采声学上升 ≥+3.0 dB、`pw-play`/harness 正常收尾、账本恒等）、6 条件 dB SPL 已登记；输出 60 格矩阵、漏检/60、`per_volume`/`per_distance` 分档漏检率与统计延迟，`verdict=REPORT` 表示报告完整（不等于 PASS）。

## 冻结与仪器


- 报告格式与样本量于 **2026-12-27T00:26:02+08:00** 冻结于 [brg-e4-freeze.json](brg-e4-freeze.json) `v10` 块（DEC-P6-008 / DEC-P6-009，先于任何 010 正式数据）。
- 冻结值：`cells_total=60`；10 句列表；音量 low/medium/high；距离 0.5/2.0 m；每格 1 次；6 条件 take 映射；`aec=apm`；外部回采基线 1000 ms/增量 3.0 dB/尾窗 350 ms；无 PASS 阈值。
- 语料实录命令与 SPL 登记格式见 [corpus/README.md](corpus/README.md)。

## 已备交付


- 驱动：`scripts/acceptance/brg-e4-driver.ts --case 010`（按冻结 60 格计划读取持久盘 takes.json 校验 recorded/sha256/时长，每格独立 harness + AEC apm，等 `ARMED` 后 `pw-play` 该格 take，记录起止标注、`--spl-json`；输出 `EV-BRG-010-driver.json`）；包装与运行隔离：`scripts/acceptance/brg-e4.sh --case 010 --corpus-root ... --takes ... --spl-json ...`。
- 统计与判定：`scripts/acceptance/brg_e4.py --case 010` + `brg_e4_lib.py` `evaluate_010`（复用 `_analyze_speech_trial` 独立重算每格检出/延迟/validity，分档聚合）；E3 合成数据单测 `tests/python/test_brg_e4_v10_stats.py`（60 格报告、缺 SPL/缺格判不完整）。
- 负责人操作指引：[corpus/README.md](corpus/README.md)。

## 执行结果


**NOT RUN（Phase A）**。无 60 格实测数据、无漏检/总数或分档数字；不得用 E3 合成数据、002 结果或 smoke 代替。

## 重跑前提与命令


1. 完成 [corpus/README.md](corpus/README.md) 语料实录中的 010 矩阵 60 takes 与 `010-spl.json`（6 条件 dB SPL），并 `eval:zh-barge:verify` 校验通过；设备空闲、默认 Sink 音量可测。
2. 正式命令：

```bash
scripts/acceptance/brg-e4.sh --case 010 \
  --freeze evidence/p6/brg-e4-freeze.json \
  --corpus-root "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge" \
  --takes "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge/takes.json" \
  --spl-json "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge/010-spl.json" \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-010-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-010-<stamp>
```

3. 产出：`verdict=REPORT` 且 `report_complete=true` 即报告完整；数据入 OQ-11 观测值与误触发/延迟报告（docs/23 报告口径），不标 PASS 阈值。负责人复核后回填本记录与 `lifecycle/P6/03`。

## 人工复核位


**待负责人复核**（Phase B 实测后）：负责人对全部漏检格听外部回采 WAV 复核，其余按 ≥10%（含最慢延迟例）抽听并签名；确认 6 条件声级计 dB 值与录音元数据一致；未签名前不得关闭 OQ-11 或宣称 010 报告完成。
