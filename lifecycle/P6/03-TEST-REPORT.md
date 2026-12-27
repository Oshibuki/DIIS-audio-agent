# P6 AEC 与 Barge-in — Test Report

> 文档版本 0.4.2 ｜ 状态：In Progress ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [自动化测试](#自动化测试) · [设备测试](#设备测试) · [P6-V8 阻塞与作废记录](#p6-v8-阻塞与作废记录) · [结果](#结果)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-27 |
| 执行者 | P6 实施工单代理（切片逐条记录） |
| 关联任务 | P6.1; P6.2; P6.3; P6.4; P6.5 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | 见下方结果与 `lifecycle/P6/02-IMPLEMENTATION-LOG.md` |

## 自动化测试

门控单测与录音回放。

- P6-V8（#77）新增 E3：`diis_loopback_monitor_tests` 7/7（`tone_band_dbfs` Hann 窗 Goertzel + 50 ms 静音确认状态机）、`tests/python/test_brg_e4_stats.py` 7/7（007/008 阈值/样本量/回执/账本恒等/独立静音重算 + 003 双入口/夹具/零打断/显式停止，含 FAIL 分支）、`tests/unit/stop-cli.test.ts` 2/2（ADR-013 CLI 显式停止入口）；合入 V4 后默认 OFF native 20/20 ctest、`PIPEWIRE_BACKEND=ON DIIS_BUILD_AEC=ON` 18/18 ctest 全过。证据 [EV-BRG-HARNESS-001](../../evidence/p6/EV-BRG-HARNESS-001.md)。

## 设备测试

外放实测与外部回采。

- TEST-BRG-003/007/008（#77）目标机 E4 **未取得有效数字 → BLOCKED**；原因与重跑前提见下节与各 Evidence 记录。E3 不冒充 E4。

## P6-V8 阻塞与作废记录


- **阻塞原因（环境）**：默认物理 Sink 用户音量被外部逐步下调（只读观测：23:37 0.07 → 00:07 0.03 → 00:13 0.01；DIIS 全程未改写音量；V4 已卸载 echo-cancel、无竞争进程）。音量 0.01（1%）时，外部 HDA 回采麦克风处 4 kHz 播放探测电平中位数 **−60.65 dBFS**（max −51.78），与静音底噪中位数 **−61.4 dBFS**（max −51.78）不可分：无法在物理边界可证伪地确证「播放中」与「物理静音」，故不造数、按 BLOCKED 收口。主 agent 裁决（2026-12-27）：不批准临时调高默认 Sink 音量；003/007/008 延后至 V10（#79 zh-barge 实录 + 001/002/009/010）负责人时间窗重跑。
- **两次作废尝试（不记分）**：`formal-20261227-000638`（00:06:38，音量 0.07→0.03：003 web 会话在漂移前完成 20/20 声学夹具确证与门控 `AEC_UNAVAILABLE`，cli 会话漂移后夹具确证退化，007/008 `tone_not_observed`；且首版缓冲上限实现有播放抖动，已修复）；`formal-20261227-001304`（00:13:04，音量 0.03→0.01：003 web 20/20，cli `tone_not_observed`，007/008 2 次后中止）。两轮产物仅留持久盘，摘要 `evidence/p6/raw/brg-e4/aborted-attempts.json`；**不产生任何验收数字**。
- **校准（不计分）**：`probe4k-20261227-001234` 在音量 0.03 下：4 kHz 探测 −48.09..−47.22 dBFS、静音底噪 max −60.72 dBFS、stop 静音 onset 103.24..121.36 ms / confirmed 146.02..163.99 ms、账本恒等成立；阈值 −54.0 dBFS / 保持 50 ms 与 007 ≤50 ms、008 ≤250 ms 于 `2026-12-27T00:12:48+08:00` 冻结于 `evidence/p6/brg-e4-freeze.json`（DEC-P6-005 修订 2，先于任何正式数据、未放宽）。证据 `evidence/p6/raw/brg-e4/calibration/`。
- **重跑口径与前提（V10 时间窗）**：设备空闲 + 默认 Sink 音量处于可测档（先跑 calibration smoke；音量档变化须登记新 DEC 更新 freeze，时间戳先于正式数据）+ Profile V 快照/还原；命令 `scripts/acceptance/brg-e4.sh --case all --freeze evidence/p6/brg-e4-freeze.json --out-dir <持久盘> --summary-dir evidence/p6/raw/brg-e4/<run>`；人工复核由负责人本人按 docs/23 抽听签名。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-BRG-001 | NOT RUN | N/A | Phase A 驱动/冻结/E3 已备（骨架 EV-BRG-001）；待负责人时间窗 Phase B E4 实测 |
| TEST-BRG-002 | NOT RUN | N/A | Phase A 驱动/冻结/E3 与 50 take 清单/实录指引已备（骨架 EV-BRG-002）；待实录与 Phase B E4 实测 |
| TEST-BRG-003 | BLOCKED | — | 环境音量 0.01 外部回采不可分；两次尝试作废不记分；待 V10 时间窗重跑（阻塞记录 EV-BRG-003）；另见 EV-BRG-SIM-001（E3 软件仿真，非 E4） |
| TEST-BRG-004 | NOT RUN | N/A | |
| TEST-BRG-005 | NOT RUN | N/A | |
| TEST-BRG-006 | NOT RUN | N/A | |
| TEST-BRG-007 | BLOCKED | — | 同环境阻塞；50 ms 阈值已冻结未放宽；待 V10 时间窗重跑（阻塞记录 EV-BRG-007）；另见 EV-BRG-SIM-001（E3 软件仿真，非 E4） |
| TEST-BRG-008 | BLOCKED | — | 同环境阻塞；250 ms 阈值已冻结未放宽；待 V10 时间窗重跑（阻塞记录 EV-BRG-008）；另见 EV-BRG-SIM-001（E3 软件仿真，非 E4） |
| TEST-BRG-009 | NOT RUN | N/A | 统计报告项；Phase A 报告格式/样本量冻结/驱动/E3 已备（骨架 EV-BRG-009）；待实录与 Phase B E4 实测 |
| TEST-BRG-010 | NOT RUN | N/A | 统计报告项；Phase A 报告格式/样本量冻结、60 格驱动、6 条件录音/SPL 指引/E3 已备（骨架 EV-BRG-010）；待实录与 Phase B E4 实测 |

## P6-V10 Phase A（#79）

Phase A 仅交付非设备代码/冻结/证据骨架/runbook；**未录音频、未跑任何出声测量、无 003/007/008/001/002/009/010 新 E4 数字**。设备测量与语料实录归负责人时间窗 Phase B。

- **E3 合成数据单测**：`tests/python/test_brg_e4_v10_stats.py` 21/21 PASS（`evaluate_001` 3 轮 PASS/1 次打断续段/2 次打断 FAIL/短轮/未收敛/观测缺口/账本断裂；`evaluate_002` 50 检出/5 漏检边界 PASS/6 漏检 FAIL/p95 >300 ms FAIL/schedule 不符/声学未观测/未 ARMED；`evaluate_009` 2 h 分段与样本量/短轮/含真插话；`evaluate_010` 60 格矩阵/缺 SPL/缺格；冻结值/样本量/未放宽检查）。全部使用合成占位产物，按 CODING_STANDARDS §6/§8 不产出任何 E4 数字。
- **冻结**：`evidence/p6/brg-e4-freeze.json` `v10` 块（DEC-P6-008/009，`recorded_at=2026-12-27T00:26:02+08:00`，先于任何正式数据）；001 ≤1 次/10 min、002 漏检 ≤10% 且 p95 ≤300 ms 未放宽；009/010 报告格式+样本量冻结（无 PASS 阈值）。
- **设备状态**：TEST-BRG-001/002/009/010 保持 **NOT RUN / PLANNED**（[骨架 EV-BRG-001](../../evidence/p6/EV-BRG-001.md)、[EV-BRG-002](../../evidence/p6/EV-BRG-002.md)、[EV-BRG-009](../../evidence/p6/EV-BRG-009.md)、[EV-BRG-010](../../evidence/p6/EV-BRG-010.md)）；TEST-BRG-003/007/008 保持 **BLOCKED**（环境音量阻塞记录与重跑前提见上节；重跑命令见 `evidence/p6/corpus/README.md`）。
- **负责人操作指引**：[evidence/p6/corpus/README.md](../../evidence/p6/corpus/README.md)（zh-barge 130 takes 实录步骤与预计时长、音量档 ~5–7% 可测要求、010 声级计 SPL 登记格式、Phase B 实测顺序 003→007-008→001→002→010→009 与命令）。
- **验证**：`npm run check` 全绿（lint/lint:python/typecheck/test:unit/test:python/validate:docs）；无音频入库；P3/P5 冻结件与 schema 零改动。

## P6 软件仿真（E3，非 E4；DEC-P6-013）

负责人 2026-12-27 裁决「实际录制不便，用软件模拟」；纯 CPU 虚拟声学回路首批实测见 [EV-BRG-SIM-001](../../evidence/p6/EV-BRG-SIM-001.md)，汇总 `evidence/p6/sim-{003,007-008,smoke}.json`（均 `env_level=E3-sim`、`evidence_level=E3`、`formal_e4=false`、`claims_e4_pass=false`）。**不改变任何设备项状态**：TEST-BRG-003/007/008 仍 **BLOCKED**，TEST-BRG-001/002/009/010 仍为 **PLANNED / NOT RUN**；仿真数字不得进入 E4 验收表。

- **003（E3-sim）**：两入口（Web HTTP / 本地 CLI）各 20/20 夹具到达 capture（3 kHz 探针峰值 −0.92 dBFS，≥−56 dBFS 帧数 512/513），回声真实进入 capture（4 kHz 中位 −34.63 dBFS，1538/1557 与 1530/1546 帧 ≥−52）；门控 40/40 窗口 `AEC_UNAVAILABLE`、`interrupt=false`；`auto_interrupts=0`、`engine.auto_stops=0`；显式停止静音 99.285 ms / 97.436 ms（≤250 ms）、账本恒等成立（unwritten 201、drain_zero 6）→ `verdict=SIM_PASS`。
- **007-008（E3-sim）**：30/30 trials ok（low/mid/high 各 10 次，prime 40/110/195 帧）；Stop Accepted p50=0.923 ms / p95=**0.975 ms**（min 0.548 / max 0.991，≤50 ms 线）；Physical Silence p50=82.613 ms / p95=**104.427 ms**（min 65.581 / max 105.115，≤250 ms 线）；回执完备性 100%、账本恒等违例 0、静音独立重算一致 → `verdict=SIM_PASS`。
- **smoke（calibration-only）**：tone present −34.63 dBFS（≥−52 裕量 17.37 dB）、静音 −120.0 dBFS、最坏裕量 85.37 dB；`verdict=SIM_INFO`（不计分、不进验收表）。
- **仿真语料**：`zh-barge-sim` 40 takes（barge-true 20 条真实 ltvox TTS + nonvoice/bg 20 条确定性合成）落持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/`（不入 git）；`zh-barge-verify.py --simulation` TOTAL_FAIL 0，不带 `--simulation` 拒收；正式 `recorded` 人声规则零放宽。
- **单测/冻结**：`tests/python/test_brg_e4_sim.py` 14 例（仿真 freeze 与阈值未放宽、E3 汇总适配、relinker 计划、仿真 verify 分支）、`tests/unit/zh-barge-sim-gen.test.ts` 6 例（确定性合成/去抖 WAV/元数据/根目录策略）、既有 120+ Python 与 TS 单测全过；仿真 freeze `evidence/p6/brg-e4-sim-freeze.json`（`recorded_at=2026-12-27T08:47:35+08:00`，先于数据）与正式 freeze 分离，正式 E4 路径不变。
- **隔离**：各轮 `governance`：默认 Sink/Source 不变、只读音量 0.06/0.50 不变、自建外模块集合不变、自有模块/节点/harness 残留=0、`restored_on_drift=false`；物理默认 Sink 最终 SUSPENDED。
