# P6 AEC 与 Barge-in — Test Report

> 文档版本 0.6.0 ｜ 状态：已通过（人工批准，2026-12-27） ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [自动化测试](#自动化测试) · [设备测试](#设备测试) · [P6-V8 阻塞与作废记录](#p6-v8-阻塞与作废记录) · [结果](#结果) · [P6 全量回归（#80，2026-12-27，基线 `18290af` + 收尾本地改动）](#p6-全量回归80-2026-12-27-基线-18290af--收尾本地改动) · [P6 软件仿真扩展（E3，非 E4；DEC-P6-013/014）](#p6-软件仿真扩展e3非-e4dec-p6-013014)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-27 |
| 执行者 | P6 实施工单代理（切片逐条记录；#80 全量回归/收尾） |
| 关联任务 | P6.1; P6.2; P6.3; P6.4; P6.5 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | 实施合并链至 `6d7bd0d`（`p6/aec-bargein`，已推送；含增量评审修复与根因修复/009 续跑）；P6 门禁签字与状态同步随本提交 |

## 自动化测试

门控单测与录音回放。

- P6-V8（#77）新增 E3：`diis_loopback_monitor_tests` 7/7（`tone_band_dbfs` Hann 窗 Goertzel + 50 ms 静音确认状态机）、`tests/python/test_brg_e4_stats.py` 7/7（007/008 阈值/样本量/回执/账本恒等/独立静音重算 + 003 双入口/夹具/零打断/显式停止，含 FAIL 分支）、`tests/unit/stop-cli.test.ts` 2/2（ADR-013 CLI 显式停止入口）；合入 V4 后默认 OFF native 20/20 ctest、`PIPEWIRE_BACKEND=ON DIIS_BUILD_AEC=ON` 18/18 ctest 全过。证据 [EV-BRG-HARNESS-001](../../evidence/p6/EV-BRG-HARNESS-001.md)。
- **P6 全阶段 E3 覆盖（#80 汇总，2026-12-27 回归）**：
  - `TEST-BRG-004/005/006`（E3，CI）**PASS**：[EV-BRG-004](../../evidence/p6/EV-BRG-004.md)/[EV-BRG-005](../../evidence/p6/EV-BRG-005.md)/[EV-BRG-006](../../evidence/p6/EV-BRG-006.md)——`diis_aec_tests` 9/9（门控纯函数九枚举全表、`test_brg_004/005/006_*`、Fake AEC 契约）、`diis_barge_in_tests` 15/15（docs/05 状态机全边、双源 near-end 融合、Fake AEC e2e、参考缺口保持 ARMED/零自动打断与恢复 reset 限速、UNAVAILABLE 零自动打断+显式停止、reset 旧代拒绝/新代重武装、provider 旧代证据拒绝）、`diis_aec_reference_tests` 7/7（参考 tee 样本对齐、代次作废/stale 写出拒收、缺口检测默认 20 帧/200 ms、断流/不连续/reset/漂移/idle）。
  - 其余 E3 支撑：`diis_aec_pw_probe_tests` 10/10（路线 B 估计 health 强制 `(estimated)`/reset 代次）、`diis_playback_cutoff_tests` 7/7（fast-drain 截流与账本恒等）、`diis_playback_driver_tests` 11/11、`diis_playback_receipt_tests`（最小 StopReceipt/控制面）、`diis_loopback_monitor_tests` 7/7、`diis_aec_apm_tests` 6/6（仅 `DIIS_BUILD_AEC=ON` 构建；合成回声/近端/health 映射/reset）、`diis_aec_apm_reject_tests` 11/11（ON 坏 prefix 拒配）；TS `tests/contract/playback-control.test.ts` 5/5（控制台/StopReceipt/物理静音分离）、`tests/unit/stop-cli.test.ts` 2/2、`tests/unit/playback-console.test.ts`、`tests/unit/zh-barge-sim-gen.test.ts` 9 例、`tests/unit/brg-e4-tts.test.ts`；Python `tests/python/test_brg_e4_stats.py` 7 例、`test_brg_e4_v10_stats.py` 21 例、`test_brg_e4_sim.py` 19 例、`test_zh_barge_corpus.py`；E3 均无 E4 数字。

## 设备测试

外放实测与外部回采。

- TEST-BRG-003/007/008（#77）目标机 E4 **未取得有效数字 → BLOCKED**；原因与重跑前提见下节与各 Evidence 记录。E3 不冒充 E4。
- **E4 设备项总体状态（#80 收口，2026-12-27）**：负责人 2026-12-27 裁决「不便实录，改软件模拟」（DEC-P6-013）——目标机 E4 **未执行**（本次未做任何设备测量、未调音量、未写持久音频配置）；`TEST-BRG-003/007/008` 保持 **BLOCKED**，`TEST-BRG-001/002/009/010` 保持 **PLANNED / NOT RUN**（`docs/11`/矩阵 token 未改 PASS）。仿真证据均为 E3 级、仅作补充参考，不进入 E4 验收表（详见 [EV-BRG-SIM-001](../../evidence/p6/EV-BRG-SIM-001.md) / [EV-BRG-SIM-002](../../evidence/p6/EV-BRG-SIM-002.md)）。
- **POC 对照（非 TEST ID，E3 适配器 + 受控数字回环）**：[EV-BRG-POC-001](../../evidence/p6/EV-BRG-POC-001.md) 双路线同素材 20 s 六维对照（外部 ERLE 中位 A 36.33 / B 80.10 dB；适配器/估计收敛；CPU/PSS；可观测性），数据后终裁路线 A（ADR-021 Accepted，DEC-P6-003）；60 s 连续三轮 smoke 误打断 0/7530。受控 null-sink 回环非物理声学边界、非 E4，不等同 docs/23:16 E4 外放 + 外部回采。
- **E3 软件仿真汇总（非 E4；DEC-P6-013/014）**：
  - `EV-BRG-SIM-001`（003/007-008）：003 两入口各 20/20 夹具确证与门控 `AEC_UNAVAILABLE`、`auto_interrupts=0`、显式停止静音 99.285/97.436 ms（SIM_PASS）；007 Stop Accepted p95=0.975 ms、008 Physical Silence p95=104.427 ms（SIM_PASS）；smoke 校准 `SIM_INFO`。
  - `EV-BRG-SIM-002`（001/002/009/010）：001 3×600 s（合计 1800.176 s）误打断 0、每轮 ≤1（SIM_PASS）；**002 50/50 有效、漏检 0% 但检测 p95=320.932 ms>冻结 300 ms（8/50 慢例）→ SIM_FAIL（阈值未放宽、未丢慢例）**；010 60/60 格有效、漏检 1/60（1.67%，`barge-true-01 low@2.0m`）、SPL 为仿真等效（SIM_PASS 报告完整、无 PASS 阈值）；**009 E3 仿真报告完整（1740/1740 段有效、7200.609 s、误打断 1739 次=869.43 次/小时、123 完整干扰循环 + 1 部分轮、播放窗内 disc 0；SIM_PASS（报告完整，无 PASS 阈值），非 E4；根因修复 DEC-P6-016）**。
  - 仿真冻结：`evidence/p6/brg-e4-sim-freeze.json` 继承正式 `v10` 阈值/样本量/仪器且未放宽；仿真未改动正式 `evidence/p6/brg-e4-freeze.json`（正式 freeze 仅按 DEC-P6-010 数据前重冻结 v10：新增 `tts_playback` 与能量/缺口调参字段，阈值/样本量未放宽）。

## P6-V8 阻塞与作废记录


- **阻塞原因（环境）**：默认物理 Sink 用户音量被外部逐步下调（只读观测：23:37 0.07 → 00:07 0.03 → 00:13 0.01；DIIS 全程未改写音量；V4 已卸载 echo-cancel、无竞争进程）。音量 0.01（1%）时，外部 HDA 回采麦克风处 4 kHz 播放探测电平中位数 **−60.65 dBFS**（max −51.78），与静音底噪中位数 **−61.4 dBFS**（max −51.78）不可分：无法在物理边界可证伪地确证「播放中」与「物理静音」，故不造数、按 BLOCKED 收口。主 agent 裁决（2026-12-27）：不批准临时调高默认 Sink 音量；003/007/008 延后至 V10（#79 zh-barge 实录 + 001/002/009/010）负责人时间窗重跑。
- **两次作废尝试（不记分）**：`formal-20261227-000638`（00:06:38，音量 0.07→0.03：003 web 会话在漂移前完成 20/20 声学夹具确证与门控 `AEC_UNAVAILABLE`，cli 会话漂移后夹具确证退化，007/008 `tone_not_observed`；且首版缓冲上限实现有播放抖动，已修复）；`formal-20261227-001304`（00:13:04，音量 0.03→0.01：003 web 20/20，cli `tone_not_observed`，007/008 2 次后中止）。两轮产物仅留持久盘，摘要 `evidence/p6/raw/brg-e4/aborted-attempts.json`；**不产生任何验收数字**。
- **校准（不计分）**：`probe4k-20261227-001234` 在音量 0.03 下：4 kHz 探测 −48.09..−47.22 dBFS、静音底噪 max −60.72 dBFS、stop 静音 onset 103.24..121.36 ms / confirmed 146.02..163.99 ms、账本恒等成立；阈值 −54.0 dBFS / 保持 50 ms 与 007 ≤50 ms、008 ≤250 ms 于 `2026-12-27T00:12:48+08:00` 冻结于 `evidence/p6/brg-e4-freeze.json`（DEC-P6-005 修订 2，先于任何正式数据、未放宽）。证据 `evidence/p6/raw/brg-e4/calibration/`。
- **重跑口径与前提（V10 时间窗）**：设备空闲 + 默认 Sink 音量处于可测档（先跑 calibration smoke；音量档变化须登记新 DEC 更新 freeze，时间戳先于正式数据）+ Profile V 快照/还原；命令 `scripts/acceptance/brg-e4.sh --case all --freeze evidence/p6/brg-e4-freeze.json --out-dir <持久盘> --summary-dir evidence/p6/raw/brg-e4/<run>`；人工复核由负责人本人按 docs/23 抽听签名。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-BRG-001 | NOT RUN | [EV-BRG-001](../../evidence/p6/EV-BRG-001.md)（骨架） | Phase A 驱动/冻结/E3 已备；**E4 未执行**（DEC-P6-013 负责人裁决软件仿真替代实录，保持 NOT RUN/PLANNED）；另见 [EV-BRG-SIM-002](../../evidence/p6/EV-BRG-SIM-002.md)（E3 软件仿真 3×600 s 误打断 0，非 E4） |
| TEST-BRG-002 | NOT RUN | [EV-BRG-002](../../evidence/p6/EV-BRG-002.md)（骨架） | Phase A 驱动/冻结/E3 与 50 take 清单/实录指引已备；**E4 未执行**（DEC-P6-013，保持 NOT RUN/PLANNED）；另见 [EV-BRG-SIM-002](../../evidence/p6/EV-BRG-SIM-002.md)（E3 软件仿真漏检 0% 但 p95 320.932 ms>300 ms SIM_FAIL，非 E4） |
| TEST-BRG-003 | BLOCKED | [EV-BRG-003](../../evidence/p6/EV-BRG-003.md)（阻塞记录） | 环境音量 0.01 外部回采不可分；两次尝试作废不记分；**E4 未执行**（DEC-P6-013，保持 BLOCKED）；另见 [EV-BRG-SIM-001](../../evidence/p6/EV-BRG-SIM-001.md)（E3 软件仿真自动打断 0/显式停止静音 99.285 & 97.436 ms，非 E4） |
| TEST-BRG-004 | PASS | [EV-BRG-004](../../evidence/p6/EV-BRG-004.md) | E3（CI）；`diis_aec_tests` 9/9 + `diis_barge_in_tests` 15/15 + `diis_aec_reference_tests` 7/7；缺口期 `interrupt=false`/`REFERENCE_GAP`/保持 ARMED/`auto_stops=0`、恢复经 reset 代次+1 与限速 |
| TEST-BRG-005 | PASS | [EV-BRG-005](../../evidence/p6/EV-BRG-005.md) | E3（CI）；`near_end=UNKNOWN`/`health=UNAVAILABLE` 均 `interrupt=false` 且 reason 精确匹配；e2e `UNAVAILABLE` 零自动打断且显式停止有效 |
| TEST-BRG-006 | PASS | [EV-BRG-006](../../evidence/p6/EV-BRG-006.md) | E3（CI）；reset 后旧代证据 `interrupt=false`/`REVERSE_GENERATION_MISMATCH`；旧代参考队列作废/stale 写出拒收、旧代不进账本 |
| TEST-BRG-007 | BLOCKED | [EV-BRG-007](../../evidence/p6/EV-BRG-007.md)（阻塞记录） | 同环境阻塞；50 ms 阈值已冻结未放宽；**E4 未执行**（DEC-P6-013，保持 BLOCKED）；另见 [EV-BRG-SIM-001](../../evidence/p6/EV-BRG-SIM-001.md)（E3 软件仿真 Stop Accepted p95=0.975 ms，非 E4） |
| TEST-BRG-008 | BLOCKED | [EV-BRG-008](../../evidence/p6/EV-BRG-008.md)（阻塞记录） | 同环境阻塞；250 ms 阈值已冻结未放宽；**E4 未执行**（DEC-P6-013，保持 BLOCKED）；另见 [EV-BRG-SIM-001](../../evidence/p6/EV-BRG-SIM-001.md)（E3 软件仿真 Physical Silence p95=104.427 ms，非 E4） |
| TEST-BRG-009 | NOT RUN | [EV-BRG-009](../../evidence/p6/EV-BRG-009.md)（骨架） | 统计报告项；Phase A 报告格式/样本量冻结/驱动/E3 已备；**E4 未执行**（DEC-P6-013，保持 NOT RUN/PLANNED）；另见 [EV-BRG-SIM-002](../../evidence/p6/EV-BRG-SIM-002.md)（E3 软件仿真 009 报告完整：7200.609 s、1739 次误打断=869.43 次/小时、123 完整干扰循环，非 E4） |
| TEST-BRG-010 | NOT RUN | [EV-BRG-010](../../evidence/p6/EV-BRG-010.md)（骨架） | 统计报告项；Phase A 报告格式/样本量冻结、60 格驱动、6 条件录音/SPL 指引/E3 已备；**E4 未执行**（DEC-P6-013，保持 NOT RUN/PLANNED）；另见 [EV-BRG-SIM-002](../../evidence/p6/EV-BRG-SIM-002.md)（E3 软件仿真 60/60 格有效、漏检 1/60、SPL 仿真等效，非 E4） |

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

## P6 全量回归（#80，2026-12-27，基线 `18290af` + 收尾本地改动）

全部为真实执行结果；目标机设备项 **未执行**（原因 DEC-P6-013，如实记录，不假装跑过）。

| 命令 / 口径 | 结果 |
|---|---|
| `npm run check`（lint / lint:python / typecheck / test:unit / test:python / validate:docs） | exit 0，`TOTAL_FAIL 0`；`test:unit` 36 pass / 0 fail；`test:python` 126 tests OK（skipped=7）；lint/ruff/typecheck 全绿 |
| `npm run test:native`（默认 `DIIS_BUILD_AEC=OFF`、零 WebRTC 依赖；由 test:unit pretest 触发构建） | **18/18 ctest PASS** |
| `npm run test:native:model-services`（`DIIS_BUILD_MODEL_SERVICES=ON`，含 `diis_tts_tests`/`diis_asr_tests`） | **21/21 ctest PASS**；`diis_tts_tests` **48 例 0 失败** |
| PipeWire+AEC ON 临时构建：`cmake -S native -B <tmp> -G Ninja -DDIIS_BUILD_PIPEWIRE_BACKEND=ON -DDIIS_BUILD_AEC=ON` → build → `ctest --timeout 300`（持久盘 WebRTC APM prefix `…/diis/deps/webrtc-audio-processing/install`，pkg-config `libwebrtc-audio-processing-1` 1.3；LtVox 模型服务无需该口径，同 V4/V8 先例；临时目录用完删除） | **19/19 ctest PASS**（含 `diis_aec_apm_tests` 6 例、`diis_aec_apm_reject_tests` 11 例、`diis_barge_in_harness` 构建链接） |
| `npm run test:contract`（`test:native:model-services` + `tests/contract/*.test.ts` + 孤儿服务 guard） | **132 tests：126 pass / 6 skipped / 0 fail**（6 skip 为目标机 opt-in 真引擎/播放）；ctest 21/21；guard 无孤儿 DIIS 服务进程 |
| `npm run test:contract:playback`（P6 控制台/控制面契约） | **5/5 pass**（降级状态、三字段 StopReceipt、幂等 stop、物理静音分离、畸形回执拒绝） |
| `.venv/bin/python -m unittest tests.python.test_brg_e4_sim`（`python3` 系统解释器下 19 tests OK skipped=1，skip 因缺 `jsonschema`） | **19/19 OK** |
| `.venv/bin/python scripts/acceptance/zh-barge-verify.py --simulation --takes <persistent>/takes.json --audio-root <persistent>` | **TOTAL_FAIL 0**（130 takes 校验通过；不带 `--simulation` 仍拒收仿真清单） |
| `.venv/bin/python scripts/validate.py` | **TOTAL_FAIL 0**（含 evidence 台账/引用、矩阵状态单 token 与 docs/11 一致、状态镜像一致、无硬编码家目录） |
| 目标机 E4（001/002/003/007/008/009/010） | **未执行**（DEC-P6-013：负责人裁决「不便实录，改软件仿真」；003/007/008 保持 BLOCKED，001/002/009/010 保持 PLANNED / NOT RUN；不造数、不把 E3 仿真记 E4） |

- **回归期发现并修复（测试确定性，不改实现/判据）**：`diis_tts_tests::non_cancel_sink_fault_maps_to_unavailable_and_stops_the_queue` 在并发构建负载下偶发失败（`session.speak(f2)` 非 Accepted）。根因：`attach_ring()` 即启 worker，若无序调度让 worker 在 `speak(f2)` 前把 f1 跑至注入 `-15`，会话合法 FAILED 而后提交被拒。修复见 `native/services/tts-ltvox/tests/tts_tests.cpp`（f1 首回调停驻→提交 f2→释放故障），既有断言未改；修复后 `diis_tts_tests` 48 例连跑 3 次 0 失败且 `test:contract` 全过。
- **P6 新增 native 测试目标计数参考**：`diis_aec_tests` 9、`diis_aec_reference_tests` 8（含 `reference_tap_purge_queued`）、`diis_barge_in_tests` 16（含固定 `playback_generation=1` 单代次缺口恢复回归）、`diis_aec_pw_probe_tests` 10、`diis_playback_cutoff_tests` 7、`diis_loopback_monitor_tests` 7；`diis_aec_apm_tests` 7（含真实 APM 单代次缺口恢复→ARMED→自动打断回归；仅 `DIIS_BUILD_AEC=ON` 构建）；`diis_aec_apm_reject_tests` 11 例（ON 构建拒配校验 + 阳性对照，ON ctest 3.2–3.5 s；默认构建亦注册为无 WebRTC 依赖 fixture，默认 ctest 3.28 s）。ON 配置共 19/19、默认 18/18、model-services 21/21。

**P6 E3/E4 分道最终表**

| Test ID | 判据环境 | 状态 | Evidence | 说明 |
|---|---|---|---|---|
| TEST-BRG-001 | E4 | NOT RUN（docs/11/矩阵：PLANNED） | EV-BRG-001（骨架）；另 EV-BRG-SIM-002（E3） | 未实测；仿真 3×600 s 误打断 0（SIM_PASS，非 E4） |
| TEST-BRG-002 | E4 | NOT RUN（PLANNED） | EV-BRG-002（骨架）；另 EV-BRG-SIM-002（E3） | 未实测；仿真 p95 320.932 ms>300 ms（SIM_FAIL，阈值未放宽，非 E4） |
| TEST-BRG-003 | E4 | BLOCKED | EV-BRG-003（阻塞记录）；另 EV-BRG-SIM-001（E3） | 未实测；仿真自动打断 0、显式停止静音 99.285/97.436 ms（SIM_PASS，非 E4） |
| TEST-BRG-004 | E3 | PASS | EV-BRG-004 | CI 自动化（`diis_aec_tests`/`diis_barge_in_tests`/`diis_aec_reference_tests`） |
| TEST-BRG-005 | E3 | PASS | EV-BRG-005 | CI 自动化 |
| TEST-BRG-006 | E3 | PASS | EV-BRG-006 | CI 自动化 |
| TEST-BRG-007 | E4 | BLOCKED | EV-BRG-007（阻塞记录）；另 EV-BRG-SIM-001（E3） | 未实测；仿真 Stop Accepted p95=0.975 ms（E3，非 E4） |
| TEST-BRG-008 | E4 | BLOCKED | EV-BRG-008（阻塞记录）；另 EV-BRG-SIM-001（E3） | 未实测；仿真 Physical Silence p95=104.427 ms（E3，非 E4） |
| TEST-BRG-009 | E4 | NOT RUN（PLANNED） | EV-BRG-009（骨架）；另 EV-BRG-SIM-002（E3） | 统计报告项；仿真 009 报告完整（7200.609 s、1739 次误打断=869.43 次/小时、123 完整干扰循环，SIM_PASS 报告完整，非 E4） |
| TEST-BRG-010 | E4 | NOT RUN（PLANNED） | EV-BRG-010（骨架）；另 EV-BRG-SIM-002（E3） | 统计报告项；仿真 60/60 格有效、漏检 1/60、SPL 合成等效（SIM_PASS 报告完整，非 E4） |

## P6 软件仿真扩展（E3，非 E4；DEC-P6-013/014）

`scripts/acceptance/brg-e4-sim.sh` 扩展到 001/002/009/010（+`all`）并完成真实 E3 仿真跑分；证据 [EV-BRG-SIM-002](../../evidence/p6/EV-BRG-SIM-002.md)，汇总 `evidence/p6/sim-{001,002,009,010}.json`（均 `env_level=E3-sim`、`evidence_level=E3`、`formal_e4=false`、`claims_e4_pass=false`、`claims_pass=false`）。**不改变任何设备项状态**：TEST-BRG-001/002/009/010 仍 **NOT RUN / PLANNED**，TEST-BRG-003/007/008 仍 **BLOCKED**；仿真数字不得进入 E4 验收表。

- **001（E3-sim）**：3 轮各 600.070 / 600.066 / 600.040 s 有效播放（合计 1800.176 s），每轮误打断 **0**（≤1 次/10 min），AEC 收敛 `armed_after_ms` 2188.369 / 2198.049 / 2288.720 ms，播放窗内采集断点 0、观测最大间隔 29.337 ms、账本恒等全部通过 → `verdict=SIM_PASS`。
- **002（E3-sim）**：50/50 有效，检出 50、漏检 0（0.0% ≤10%）；检测延迟 min 180.025 / p50 **270.706** / p95 **320.932** / max 399.990 ms（冻结线 p95 ≤300 ms，8/50 >300 ms）→ 按冻结口径 **`verdict=SIM_FAIL`**（阈值未放宽、未丢弃慢例）；打断触发时间（披露）p50 419.959 / p95 562.001 ms。
- **010（E3-sim）**：60/60 格有效，漏检 1/60（1.67%，`barge-true-01 low@2.0m`），检出延迟 n=59 min 249.282 / p50 299.997 / p95 449.463 / max 529.326 ms；按音量 low 19/20、medium 20/20、high 20/20；按距离 0.5 m 30/30、2.0 m 29/30；6 条件用仿真等效 `010-spl-sim.json`（high@0.5 m=64.0 dB 参考，非声级计实测）→ `verdict=SIM_PASS`（报告完整，`verdict_raw=REPORT`，报告项无 PASS 阈值，`claims_pass=false`）。
- **009（E3-sim）**：**报告完整（SIM_PASS，`verdict_raw=REPORT`，`claims_pass=false`；非 E4）**。汇总 `evidence/p6/sim-009.json`（raw `009-20261227-120549`，持久盘 2.6 GB，不入 git）：1740/1740 段有效（`discarded_attempts=0`），有效播放 **7200.609 s**（2.0002 h ≥7200 s），播放窗内采集断点 **0**（`prestart_disc_frames=3033` 披露）、`capture_xrun`/`capture_reconnect` 0、观测最大间隔 ≤67.154 ms（≤500 ms）、`armed_after_ms` 2258.054–4827.295 ms（≤10 s）；误打断 **1739 次 / 2.0002 h = 869.4265 次/小时**（全部 `OK`，干扰语料触发自动打断；另 1 段显式停止收束）；干扰 2476 clips = **123 个完整 20 条循环** + 1 部分轮（16 条），20/20 项覆盖；30 min 分箱误打断 429/439/436/435（残余 bin5 0.609 s 为 0）。顶层 23 项检查全部 PASS；`report_only=true` 无 PASS 阈值，不得与 E4 混比。
- **009 根因修复（DEC-P6-016）**：前次阻塞 s23「`disc=true`→`reference_gap`→reset 后永不复位」主因是引擎缺陷（单代次 `playback_generation=1` 下 reset 后期望代次 2，后续 gen-1 参考被 APM provider 当 stale 拒收、`reference_ready_` 永不复位；正式 E4 同源路径受影响），不是仿真重连时序；已修 `tryResetAec` 清空参考队列 + reset 后同代参考重新锚定到新 epoch（旧证据仍 `REVERSE_GENERATION_MISMATCH`、限速 ≤3/分钟保留）；仿真侧 F2 起播链接门 + gate 后采基线 + 009 按分析器口径淘汰无效段并披露（本次 0 淘汰）共同保证长跑稳定。回归：Fake（`diis_barge_in_tests` 16/16）与真实 APM（`diis_aec_apm_tests` 7/7）固定 `playback_generation=1` 的缺口恢复→ARMED→自动打断用例、`diis_aec_reference_tests` 8/8（含 purge）、Python `test_brg_e4_sim.py` 21 例、TS `brg-e4-sim-links` 5 例。
- **语料/冻结**：`zh-barge-sim` 130 takes（`takes.json` sha `78a8901b…`，verify `--simulation` TOTAL_FAIL 0）；正式 v10 阈值/样本量/仪器由仿真 freeze 继承正式 freeze（未放宽）；新增 DEC-P6-014（`recorded_at=2026-12-27T09:04:42+08:00` 先于数据）与 DEC-P6-016（根因修复/009 续跑，`recorded_at=2026-12-27T11:44:00+08:00` 先于 009 续跑数据）；仿真未改动正式 freeze（正式 freeze 仅按 DEC-P6-010 数据前重冻结 v10 的 `tts_playback` 与能量/缺口调参字段，阈值/样本量未放宽）。
- **实现修复（非阈值）**：harness 启动参考空闲（`setPlaybackIdle`）；`ReferenceGapDetector` idle 仅显式退出并清参考锚点；`PipeWirePlaybackSink` `PW_STREAM_FLAG_INACTIVE` 防启动前写出污染 RMS 基线；单声道 `pw-play:output_MONO` relink；relinker 并行重连/完全链接前快轮询；连续段 6 s 静音确认等待；播放窗内采集断点口径；F1 单代次参考缺口恢复（`barge_in_engine.cpp`/`aec_reference_tap`）；F2 harness `--start-gate-file` + driver `pw-link` 链接稳定门；gate 前不采 RMS 基线；009 无效段淘汰与披露、紧凑汇总。
- **外部环境事件**：测量期间物理默认音量被本机外部手动调整（非 DIIS；脚本/驱动只读、不写音量/持久配置）：sink 0.06→0.76（009 运行期间外部 `0.76→0.13`，source 0.27 不变）、source 0.50→0.44→0.33；010 与 009 汇总 `governance.device_volumes_unchanged=false` 保留为外部漂移观测（脚本原样 exit 1 / 隔离检查非零行为未放宽；驱动/分析完成并写出汇总）；默认路由/外模块集合不变、残留 0。
- **验证**：`tests/python/test_brg_e4_sim.py`（21 例）、`tests/unit/zh-barge-sim-gen.test.ts`（9 例）、`tests/unit/brg-e4-sim-links.test.ts`（5 例）、native `diis_aec_reference_tests` 8/8 / `diis_barge_in_tests` 16/16 / `diis_aec_apm_tests` 7/7（AEC ON 构建）；`npm run check` 全绿、`.venv/bin/python scripts/validate.py` TOTAL_FAIL 0。
