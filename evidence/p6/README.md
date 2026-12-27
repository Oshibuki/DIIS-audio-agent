# P6 AEC 与 Barge-in 证据索引

> 文档版本 0.1.3 ｜ 状态：Draft ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[台账](#台账) · [原始产物纪律](#原始产物纪律)

## 台账


权威证据台账见 [docs/13](../../docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md)；本目录为 P6 证据记录与清单的落点。

| Evidence ID | 等级 | 关联 | 摘要 |
|---|---|---|---|
| [EV-BRG-POC-001](EV-BRG-POC-001.md) | 受控数字回环（非物理声学边界，非 TEST ID）/适配器 E3 | P6-V4 #73（非 TEST ID） | 双路线同素材六维对照，OQ-07 终裁数据（null-sink 数字回环口径，不等同 docs/23 E4 外放 + 外部回采） |
| [EV-BRG-BUILD-001](EV-BRG-BUILD-001.md) | E4（构建/ON 冒烟）+ E3（合成信号单测） | P6-V3 #72（非 TEST ID） | WebRTC APM 路线 A 源码构建、许可证/版本登记、`DIIS_BUILD_AEC` 开关与进程内适配器 |
| [EV-BRG-HARNESS-001](EV-BRG-HARNESS-001.md) | E3（CI/开发机自动化；不含 E4 数字） | P6-V8 #77（非 TEST ID） | barge-in harness CLI、外部回采静音检测器、E4 驱动/分析脚本与运行隔离纪律 |
| [EV-BRG-SIM-001](EV-BRG-SIM-001.md) | **E3 软件仿真（非 E4）** | TEST-BRG-003/007-008 仿真（DEC-P6-013，#79 后续） | 虚拟声学回路（null-sink + module-loopback + 自有流重连 + `pw-play --target=0`）；仿真 freeze 与语料 `zh-barge-sim`；003 自动打断=0、007-008 p95=0.975/104.427 ms；**不改变设备项 BLOCKED/PLANNED 状态** |
| [EV-BRG-SIM-002](EV-BRG-SIM-002.md) | **E3 软件仿真（非 E4）** | TEST-BRG-001/002/009/010 仿真（DEC-P6-013/014，#79 后续） | 扩展仿真 001/002/009/010：001 3×600 s 误打断 0（SIM_PASS）；002 漏检 0 但 p95 320.932 ms>300 ms（SIM_FAIL，阈值未放宽）；010 60 格有效漏检 1 格（SIM_PASS 报告完整，SPL 为仿真等效）；009 E3 仿真报告完整（1740/1740 段有效、7200.609 s、1739 次误打断=869.43 次/小时、123 个完整干扰循环，SIM_PASS 报告完整/无 PASS 阈值，`sim-009.json`；根因修复 DEC-P6-016）；**不改变 001/002/009/010 的 PLANNED/NOT RUN 状态** |
| [EV-BRG-004](EV-BRG-004.md) | **E3 PASS**（CI） | TEST-BRG-004 | `diis_aec_tests`/`diis_barge_in_tests`/`diis_aec_reference_tests`：缺口期 `interrupt=false`/`REFERENCE_GAP`、保持 ARMED、`auto_stops=0`、恢复经 reset 代次+1 与限速 |
| [EV-BRG-005](EV-BRG-005.md) | **E3 PASS**（CI） | TEST-BRG-005 | `near_end=UNKNOWN`/`health=UNAVAILABLE` 门控拒绝（`NEAR_END_UNKNOWN`/`AEC_UNAVAILABLE`），e2e 零自动打断、显式停止有效 |
| [EV-BRG-006](EV-BRG-006.md) | **E3 PASS**（CI） | TEST-BRG-006 | reset 后旧代证据 `interrupt=false`/`REVERSE_GENERATION_MISMATCH`；旧代参考队列作废/stale 写出拒收、旧代不进账本 |
| [EV-BRG-003](EV-BRG-003.md) | **BLOCKED**（E4 待测；E4 未执行） | TEST-BRG-003 | 默认 Sink 用户音量被外部下调至 0.01，外部回采探测不可分；两次尝试作废不记分；DEC-P6-013 仿真替代（E4 保持 BLOCKED），另见 EV-BRG-SIM-001（E3） |
| [EV-BRG-007](EV-BRG-007.md) | **BLOCKED**（E4 待测；E4 未执行） | TEST-BRG-007 | 同环境阻塞；阈值 50 ms 冻结未放宽；≥30 次同批驱动/检查已备；DEC-P6-013 仿真替代（E4 保持 BLOCKED），另见 EV-BRG-SIM-001（E3） |
| [EV-BRG-008](EV-BRG-008.md) | **BLOCKED**（E4 待测；E4 未执行） | TEST-BRG-008 | 同环境阻塞；阈值 250 ms 冻结未放宽；外部回采静音检测/fast-drain/独立复核已备；DEC-P6-013 仿真替代（E4 保持 BLOCKED），另见 EV-BRG-SIM-001（E3） |
| [EV-BRG-001](EV-BRG-001.md) | **PLANNED / NOT RUN**（E4 骨架，未测） | TEST-BRG-001 | 3×10 min 三轮纯回声驱动/判定与阈值样本冻结已备（DEC-P6-008/009）；无 E4 数字；DEC-P6-013 仿真替代，另见 EV-BRG-SIM-002（E3） |
| [EV-BRG-002](EV-BRG-002.md) | **PLANNED / NOT RUN**（E4 骨架，未测） | TEST-BRG-002 | 50 次 zh-barge-true 插话驱动/判定与阈值样本冻结已备；无 E4 数字；DEC-P6-013 仿真替代，另见 EV-BRG-SIM-002（E3） |
| [EV-BRG-009](EV-BRG-009.md) | **PLANNED / NOT RUN**（E4 骨架，未测） | TEST-BRG-009 | ≥2 h + 干扰循环统计报告项；报告格式/样本量冻结与驱动已备；无 E4 报告；DEC-P6-013 仿真替代，另见 EV-BRG-SIM-002（E3 仿真 009 报告完整：7200.609 s、1739 次误打断=869.43 次/小时、123 完整干扰循环，非 E4） |
| [EV-BRG-010](EV-BRG-010.md) | **PLANNED / NOT RUN**（E4 骨架，未测） | TEST-BRG-010 | 3 音量×2 距离×10 句=60 格统计报告项；矩阵/SPL 登记/驱动已备；无 E4 报告；DEC-P6-013 仿真替代，另见 EV-BRG-SIM-002（E3） |

## 原始产物纪律


- 回采 WAV、逐帧回采 JSONL、写账本 JSONL、观测 JSONL 与 harness 日志一律留在持久盘（`${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/` 下），**不入 git**（`.gitignore` 的 `*.wav` + 校验纪律双保险）。
- 入库的只有小型汇总 JSON（`evidence/p6/raw/brg-e4/`）、阈值/仪器冻结记录 `evidence/p6/brg-e4-freeze.json` 与证据记录 Markdown；汇总不含 `/home` 绝对路径，仅记原始目录 basename 与相对文件路径。
- 仿真汇总 `evidence/p6/sim-*.json` 为精简版：保留顶层字段与每 cell/trial/segment 标量字段，`checks` 数组裁为 `checks_summary {total, passed, failed}` + `failed_checks`（完整 `checks` 随 raw 留持久盘；可用 `scripts/acceptance/brg_e4_trim_sim.py` 确定性重建），顶层 `isolation_ok`/`runner_exit` 反映 governance 治理结果（`verdict=SIM_PASS` 仅表示分析判定）。
- 人工复核（docs/23 §证据采集与人工复核）：TEST-BRG-003 的 20 次插话夹具窗口、TEST-BRG-007/008 的全部 stop 事件按 ≥10% 抽听复核结论与签名由项目负责人本人录入；未复核前记录中如实标注「人工复核位待负责人」。
