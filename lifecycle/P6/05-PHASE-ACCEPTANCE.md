# P6 AEC 与 Barge-in — Phase Acceptance

> 文档版本 0.6.0 ｜ 状态：已通过（人工批准，2026-12-27） ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [Acceptance Criteria](#acceptance-criteria) · [Exit Criteria](#exit-criteria) · [未达标与偏差清单](#未达标与偏差清单) · [Documentation Gate 十三项自检](#documentation-gate-十三项自检) · [已验事实清单](#已验事实清单) · [待负责人动作](#待负责人动作) · [结论](#结论) · [人工签字记录由项目负责人填写](#人工签字记录由项目负责人填写)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-27 |
| 执行者 | AI 代理（P6-V1..V11 实施/收尾流水线；E4 实测与门禁签字归项目负责人） |
| 关联任务 | P6.1; P6.2; P6.3; P6.4; P6.5 |
| 关联 ADR | [ADR-004](../../adr/ADR-004-AEC-PROTECTED-BARGE-IN.md)、[ADR-021](../../adr/ADR-021-AEC-ENGINE-ROUTE.md)（Accepted，路线 A），索引见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | 实施合并链至 `6d7bd0d`（`p6/aec-bargein`，已推送；含仿真管线/扩展、评审修复 A/B/C、增量评审修复 `646800b`、根因修复与 009 续跑 `6d7bd0d`）；P6 门禁签字与状态同步随本提交 |

> **本文件为已签字的验收记录**：AI 完成全部可自动化与可留痕的门禁自检，如实列出事实、缺口与待确认项后送签；项目负责人于 2026-12-27 签字（APPROVED，见「人工签字记录」），关闭 #69/#7 与 push 均经其明确授权。

## Acceptance Criteria

- [x] 实现交付完成：AEC 引擎（路线 A WebRTC APM 进程内适配器 + 路线 B POC-only 对照）、参考 tee/generation/缺口检测、`decideBargeIn` 门控与状态机、sink fast-drain 截流与 `discarded_unwritten` 账本、最小 `StopReceipt`/控制面/Web 控制台、barge-in harness/外部回采/E4 驱动全部合入 `p6/aec-bargein`
- [x] 全量回归绿（2026-12-27，`18290af` + V11 收尾改动，真实执行；增量评审修复后于 `6d7bd0d` 复跑 `npm run check` TOTAL_FAIL 0、`test:native:model-services` 21/21、`test:contract:playback` 5/5、`test_brg_e4_sim` 25/25、`validate.py` TOTAL_FAIL 0；详见 [03-TEST-REPORT.md](03-TEST-REPORT.md)）
  - `npm run check` **TOTAL_FAIL 0**（lint / lint:python / typecheck / `test:unit` 36/36 / `test:python` 126 tests OK skipped=7 / validate）
  - `npm run test:native` **18/18**；`npm run test:native:model-services` **21/21**（`diis_tts_tests` 48 例 0 失败）
  - PipeWire+AEC ON 临时构建 `ctest` **19/19**（含 `diis_aec_apm_tests`；临时目录已删）
  - `npm run test:contract` **132 tests：126 pass / 6 skipped / 0 fail**（ctest 21/21 + guard 无孤儿）；`test:contract:playback` **5/5**
  - `tests.python.test_brg_e4_sim` **25/25**（增量评审修复后复跑）；`zh-barge-verify.py --simulation` **TOTAL_FAIL 0**；`.venv/bin/python scripts/validate.py` **TOTAL_FAIL 0**
- [x] E3 自动化测试：`TEST-BRG-004/005/006` **PASS（E3）**——[EV-BRG-004](../../evidence/p6/EV-BRG-004.md)、[EV-BRG-005](../../evidence/p6/EV-BRG-005.md)、[EV-BRG-006](../../evidence/p6/EV-BRG-006.md)；`docs/11` 与验收矩阵状态 token 一致（PASS）
- [ ] **E4 设备项 `TEST-BRG-001/002/009/010` PASS**：**未满足**——保持 `PLANNED / NOT RUN`（无 E4 实测；负责人 2026-12-27 裁决 DEC-P6-013「实际录制不便，用软件模拟」，E4 未执行）。**签字裁决**：项目负责人 2026-12-27 签字 APPROVED，确认接受 DEC-P6-013 仿真替代并保留 E4 缺口披露，本项如实保持未勾选
- [ ] **E4 设备项 `TEST-BRG-003/007/008` PASS**：**未满足**——保持 `BLOCKED`（环境音量阻塞既有记录 + DEC-P6-013 仿真替代，E4 未执行）。**签字裁决**：同上，签字附条件接受并保留 `BLOCKED` 披露
- [ ] **五项指标有 E4 实测值（OQ-11）**：**未满足**——阈值已在数据前冻结，E4 未实测；E3 仿真数字仅作补充证据，不冒充 E4 实测值（签字确认：OQ-11 保持 Open，待负责人后续处置）
- [x] 偏差与决策全部留痕：`DEC-P6-001`..`DEC-P6-016` 齐全、编号唯一无重复（[04-DEVIATIONS-AND-DECISIONS.md](04-DEVIATIONS-AND-DECISIONS.md)）；OQ-07/OQ-08/OQ-11 指向已补记
- [x] 证据与台账：`EV-BRG-POC-001`/`EV-BRG-BUILD-001`/`EV-BRG-HARNESS-001`/`EV-BRG-004/005/006`/`EV-BRG-001/002/003/007/008/009/010`/`EV-BRG-SIM-001/002` 已在 `docs/13` 登记；`docs/11`/矩阵/`03`/`evidence/p6/` 引用一致
- [x] 状态镜像随签字同步：送签时四文件规范行保持「P0–P5 已通过；P6–P13 未开始」；2026-12-27 签字后已同步为「P0、P1、P2、P3、P4、P5、P6 已通过；P7–P13 未开始。」，`docs/10` P6 行与 `docs/16` P06 行同步完成态
- [x] **人工签字**：2026-12-27 项目负责人签字 APPROVED（见「人工签字记录」）

## Exit Criteria

- [ ] 上述条件全部有证据且全部满足——**未完全满足**：E4 设备项未实测/未 PASS（见「未达标与偏差清单」）；**签字裁决（2026-12-27）**：项目负责人签字 APPROVED，确认接受 DEC-P6-013 仿真替代并保留 E4 缺口/仿真 SIM_FAIL/治理漂移如实披露（条件见签字记录）
- [x] Documentation Gate 十三项执行者自检通过（下表；门禁放行以负责人签字为准）
- [x] 独立人工签字（2026-12-27 项目负责人 APPROVED，见「人工签字记录」）

## 未达标与偏差清单

1. **E4 设备项未执行、未 PASS（核心缺口）**：负责人 2026-12-27 裁决「实际录制不便，用软件模拟」（DEC-P6-013）。`TEST-BRG-003/007/008` 保持 **BLOCKED**（原有环境音量阻塞记录仍有效，未重跑），`TEST-BRG-001/002/009/010` 保持 **PLANNED / NOT RUN**。**未标 PASS、未伪造 E4 数字**；`docs/11` 判据文字/阈值/状态 token 与矩阵一致。
2. **E3 软件仿真仅补充证据（非 E4）**：`EV-BRG-SIM-001`（003/007-008 `SIM_PASS`；007 Stop Accepted p95=0.975 ms、008 Physical Silence p95=104.427 ms、003 自动打断 0/显式停止静音 99.285 & 97.436 ms）；`EV-BRG-SIM-002`（001 3×600 s 误打断 0 `SIM_PASS`；**002 漏检 0% 但检测 p95=320.932 ms>冻结 300 ms → `SIM_FAIL`，阈值未放宽、未丢慢例**；010 60/60 格有效、漏检 1/60、SPL 为仿真等效；009 E3 仿真报告完整（1740/1740 段有效、7200.609 s、1739 次误打断=869.4265 次/小时、123 完整干扰循环 + 1 部分轮，`SIM_PASS` 报告完整/无 PASS 阈值；根因修复 DEC-P6-016；外部物理 sink 音量 `0.76→0.13` 漂移仅记治理观测、脚本隔离检查非零退出；非 E4））。仿真冻结继承正式 `v10` 且未放宽；仿真未修改正式 freeze——正式 freeze 本次仅按 DEC-P6-010（数据前 2026-12-27T00:52:38+08:00）重冻结 v10（新增 `tts_playback` 与能量/缺口调参字段），阈值/样本量未放宽。
3. **OQ-08 耳机低回声路径：NOT COVERED**：按入口裁决 Q8，RK-18 无 USB 声卡/耳机硬件载体；不做虚拟节点替代、E3 不冒充 E4；OQ-08 保持 Open。
4. **OQ-11 无 E4 实测值**：五项指标仅冻结 Proposed 阈值（DEC-P6-005/008/009/010），E4 未实测；OQ-11 保持 Open，仿真数字仅参考。
5. **回归期测试确定性同步（非判据/实现语义变化）**：全量回归发现 `diis_tts_tests::non_cancel_sink_fault_maps_to_unavailable_and_stops_the_queue` 存在测试排序竞态（`attach_ring()` 即启 worker，f1 终端故障可先于 `speak(f2)`）；已用引擎停驻点确定性化，既有断言未改，48 例连跑 3 次 + contract 全过（记录于 `02`/`03`，DEC-P6-001 同族，不新增 DEC）。
6. **状态镜像未改**：P6 未签字前不将 README/docs/14/AGENTS.md/docs/10 改为「P6 已通过」；`docs/16` P06 行维持 OPEN；关闭 #69/#7 与 push 均待负责人批准。
7. **010/009 仿真轮外部物理音量漂移（治理探针失败，脚本原样 exit 1）**：`010` 仿真运行（raw basename `010-20261227-100401`；sink `0.06 → 0.76`、source `0.50 → 0.44 → 0.33`）与 `009` 仿真运行（raw basename `009-20261227-120549`；sink `0.76 → 0.13`、source 0.27）期间，目标机物理默认设备音量被本机外部手动调整（非 DIIS；脚本/驱动全程只读、不调音量、不写持久音频配置）。脚本治理探针记录 `device_volumes_unchanged=false`、`brg-e4-sim.sh` 原样 exit 1（汇总 `governance` 同快照，顶层 `isolation_ok=false`、`runner_exit=1`）；驱动/分析完成并写出 `sim-010.json`/`sim-009.json`（`verdict=SIM_PASS` 仍只表示分析报告完整，非 E4；`sim-009.json` 顶层 `isolation_ok=false`/`runner_exit=1`）。虚拟回路走自建 `diis-sim-playback`/`diis-sim-mic` null-sink 与 `module-loopback`，不经过物理默认 sink/source，测量数值不受该漂移影响；默认路由/自建外模块/残留核对均通过。需负责人知悉并确认接受或要求重跑 010/009 仿真。

## Documentation Gate 十三项自检

| # | 门禁项 | 自检结果 | 依据 |
|---|---|---|---|
| 1 | 交付文件齐全 | 通过（自检） | `native/audio-worker/`（AEC APM/PW 适配器、参考 tee/缺口、barge-in 引擎/状态机、截流/StopReceipt/控制面、harness）、`src/playback/`（控制客户端/Web 控制台/stop CLI）、`scripts/acceptance/`（POC、E4、仿真、zh-barge 工具链）、`evidence/p6/EV-*`、`lifecycle/P6/00`–`06`、`docs/22`/`23`、`ADR-021` |
| 2 | 必填字段无缺 | 通过（自检） | `00`–`06` 元数据齐全（状态已通过/已生效，日期/执行者/Commit 已回填）；`05` 人工签字栏已由项目负责人于 2026-12-27 回填 APPROVED |
| 3 | 接口与代码一致 | 通过（自检） | 冻结契约 `schemas/diis-v0.3.schema.ts`（`AECProvider`/`AecObservation`/`TurnDecisionProvider`/`BargeInReason`/`StopReceipt` 等）签名零改动；P3 冻结件（`PlaybackController`/`FrameRing`/`PipeWireDeviceBackend`）零改动；`docs/22`/`23` 与实现/DEC 口径一致 |
| 4 | Test ID 真实存在 | 通过（自检） | 未新增/未编造 Test ID；`validate.py` `test-ids-unique`（84）、`test-references-exist` PASS |
| 5 | 测试状态有证据 | 通过（自检） | `TEST-BRG-004/005/006` PASS（E3，EV-BRG-004/005/006）；`TEST-BRG-003/007/008` BLOCKED、`001/002/009/010` PLANNED（docs/11 与矩阵状态列单 token 一致；`matrix-status-single-token`/`matrix-vs-spec-status` PASS）；E3 仿真另有 EV-BRG-SIM-001/002 注记且不改变 token |
| 6 | 无未记录的架构变化 | 通过（自检） | ADR-004 Accepted、ADR-021 Accepted（DEC-P6-003）、DEC-P6-001..016 全留痕；新增件/接缝均在 `docs/22`/`02` 与 DEC 记录 |
| 7 | 技术资料未过期 | 通过（自检） | WebRTC APM pin `v1.3`/sha256/许可证与 BUILD-INFO 登记；PipeWire 1.6.4 目标机事实；P6 规格基线 2026-12-26（未超过 90 天窗口） |
| 8 | 链接有效 | 通过（自检） | `validate.py` `markdown-links-fences-headers` PASS；`finalize.py` 重建文档索引与追踪矩阵无缺失 |
| 9 | Roadmap 已更新 | 通过（自检） | `docs/10` P6 行已随签字同步为已通过（2026-12-27 人工签字，签字记录见本文件）；实现/测试事实在 `lifecycle/P6/00`–`04` 与 `docs/13` 同步 |
| 10 | Handoff 完成 | 通过（自检） | [06-NEXT-PHASE-HANDOFF.md](06-NEXT-PHASE-HANDOFF.md) 已按 P7 入口条件填写（含遗留/阻塞/OQ 现状） |
| 11 | 阶段状态同步 | 通过（自检） | 四镜像规范行逐字一致，签字后同步为「P0、P1、P2、P3、P4、P5、P6 已通过；P7–P13 未开始。」；`phase-status-sync`/`no-stale-status-phrases` PASS |
| 12 | 证据台账与证据记录一致 | 通过（自检） | `evidence-ledger-covers-records`/`evidence-references-exist` PASS；`docs/13` 已登记 EV-BRG-001..010（004/005/006 本次新增）、POC/BUILD/HARNESS/SIM-001/002；矩阵/`docs/11`/03 引用全部落到真实记录 |
| 13 | 无硬编码用户家目录路径 | 通过（自检） | `no-hardcoded-user-home-paths` PASS；新增脚本/证据使用 `${XDG_DATA_HOME:-$HOME/.local/share}` 与环境变量/占位符，无 `/home/<user>` 字面量 |

## 已验事实清单

**E3（CI/开发机自动化，均有真实回归记录）**
1. TEST-BRG-004（EV-BRG-004）：`diis_aec_tests` 9/9、`diis_barge_in_tests` 15/15、`diis_aec_reference_tests` 7/7——缺口期 `interrupt=false`/`REFERENCE_GAP`、保持 ARMED、`auto_stops=0`，恢复经 `resetAec("reference_gap_recovery")` 代次+1 与 ≤3 次/分钟限速。
2. TEST-BRG-005（EV-BRG-005）：`near_end=UNKNOWN` → `NEAR_END_UNKNOWN`、`health=UNAVAILABLE` → `AEC_UNAVAILABLE`，均 `interrupt=false`；e2e `UNAVAILABLE` 零自动打断且显式停止有效。
3. TEST-BRG-006（EV-BRG-006）：reset 后旧代证据 `REVERSE_GENERATION_MISMATCH` 拒绝；旧代参考队列作废/stale 写出拒收、旧代不进账本；provider 返回旧代证据被拒（p6/fixa F1）。
4. 支撑件：门控九枚举全表与 fail-closed 顺序、docs/05 五态状态机合法/非法边、参考 tee 样本级对齐与缺口检测、fast-drain 截流与 `submitted = written + discarded_stale + discarded_unwritten` 恒等、StopReceipt 三字段幂等/`submitted_frontier` 与账本末行核对、Web 控制台/控制面契约、路线 B 适配器估计 health 强制 `(estimated)`、路线 A APM 合成信号单测与坏 prefix 拒配（ON 11 例）、`diis_tts_tests` 48 例（含 DEC-P6-001 竞态修复与回归期确定性同步）。
5. 全量回归（2026-12-27）：`npm run check` TOTAL_FAIL 0（unit 36/36、python 126 OK skipped=7；增量修复后复跑 `test_brg_e4_sim` 25/25、check TOTAL_FAIL 0）；native 默认 18/18、model-services 21/21；PipeWire+AEC ON 临时构建 19/19；contract 132 tests（126 pass/6 skip/0 fail）、contract:playback 5/5；`zh-barge-verify.py --simulation` TOTAL_FAIL 0；`scripts/validate.py` TOTAL_FAIL 0。

**非 TEST ID 评估证据（等级分道）**
6. 路线 POC（EV-BRG-POC-001；受控数字回环非物理声学边界 + E3 适配器单测，非 E4）：双路线同素材六维对照后终裁路线 A；ADR-021 Accepted（DEC-P6-003）。60 s 连续三轮纯回声 smoke 误打断 0/7530。
7. 构建/适配器（EV-BRG-BUILD-001）：WebRTC APM pin `v1.3` 持久盘 prefix、BSD-3-Clause/abseil Apache-2.0 登记、`DIIS_BUILD_AEC` 默认 OFF/ON 拒配强校验；ON ctest 19/19。
8. 端到端 harness 与外部回采（EV-BRG-HARNESS-001）：真实 Sink+采集+截流+StopReceipt 控制面+可选 APM+外部回采静音检测，Profile V 清理纪律与设备空闲门。
9. E3 软件仿真（EV-BRG-SIM-001/002，非 E4）：003 自动打断 0/显式停止静音 99.285 & 97.436 ms；007/008 p95=0.975 / 104.427 ms；001 3×600 s 误打断 0（SIM_PASS）；002 漏检 0% 但 p95=320.932 ms>300 ms（**SIM_FAIL**，阈值未放宽）；010 60/60 格有效、漏检 1/60、SPL 仿真等效；009 E3 报告完整（7200.609 s、1739 次误打断=869.43 次/小时、123 完整干扰循环，SIM_PASS 报告完整，非 E4）。（010/009 轮治理快照 `device_volumes_unchanged=false`、脚本 exit 1，见未达标与偏差清单第 7 条。）

**未验事实（如实声明）**
10. 目标机 E4（001/002/003/007/008/009/010）**未执行**；OQ-08 耳机低回声路径 **NOT COVERED**（RK-18）；OQ-11 五项指标无 E4 实测值。

## 待负责人动作

1. ~~**独立门禁签字**：请复核本送签稿并决定「APPROVED / 附条件通过 / 驳回」；在「人工签字记录」栏填写签字结论/日期/条件。签字前 AI 不自动放行、不关闭 #69/#7。~~ **已执行（2026-12-27）**：负责人指示「push 吧，签字关 #69/#7」，签字栏已回填 APPROVED；#69/#7 随签字关闭。
2. ~~**E4 设备项处置（二选一或部分组合）**~~ **已确认（2026-12-27，签字）**：接受 `DEC-P6-013` 仿真替代——`TEST-BRG-003/007/008` 保持 BLOCKED、`001/002/009/010` 保持 PLANNED/NOT RUN，以 E3 仿真作为补充证据并保留 E4 缺口披露（含 002 仿真 SIM_FAIL；009 E3 仿真报告完整但非 E4）。
3. **OQ 裁决**：签字确认 `OQ-07` 路线 A 决议（ADR-021 Accepted）；`OQ-08` NOT COVERED 保持 Open；`OQ-11` 无 E4 实测值保持 Open（OQ 表关闭动作归负责人后续处置，不阻塞放行）。
4. **遗留决策**：`002` 仿真 SIM_FAIL 与 `009` E3 报告完整（误打断 869.4265 次/小时为 E3 统计）按 E3 补充证据留档，是否补 E4 实测归负责人后续处置。
5. ~~**issue 与 push**：批准 `p6/aec-bargein` 本地提交 push、合并 `main` 走 PR，以及关闭 spec #69 与阶段追踪 #7（均未执行、待批准）。~~ **已批准并执行（2026-12-27）**：负责人指示「push 吧，签字关 #69/#7」；`p6/aec-bargein` 已推送，`#69` 与 `#7` 已关闭；合并 `main` 另走 PR 单独批准。
6. **复核 DEC-P6-013/014/015/016 与回归期测试确定性同步**（`tts_tests.cpp` 单用例停驻点，不改判据/实现行为）——签字确认（2026-12-27）。
7. ~~**确认接受或重跑 010/009 仿真**~~ **已确认接受（2026-12-27，签字）**：`010`/`009` 仿真轮外部物理默认音量漂移致治理探针 `device_volumes_unchanged=false`、脚本 exit 1（raw `010-20261227-100401`、`009-20261227-120549`），保留 `isolation_ok=false`/`runner_exit=1` 披露，虚拟回路测量不受影响，不要求重跑。

## 结论

**已通过（APPROVED，人工批准，2026-12-27）**——送签稿核验事实（上两节）经项目负责人审阅并签字；E4 设备项按 `DEC-P6-013` 保持 `BLOCKED`/`PLANNED` 并如实披露（含 002 仿真 SIM_FAIL、009 E3 报告完整但非 E4、010/009 外部音量漂移治理观测），OQ-08/OQ-11 保持 Open 归负责人后续处置，不阻塞阶段放行。#69（spec）与 #7（追踪）随签字关闭；`p6/aec-bargein` 获授权 push，`main` 合并另走 PR。

### 人工签字记录（由项目负责人填写）

| 项目 | 内容 |
|---|---|
| 验收结论 | 批准通过（APPROVED） |
| 签字人 | 项目负责人（chjlxxc，通过 omp 会话明确指示「push 吧，签字关 #69/#7」，2026-12-27） |
| 签字日期 | 2026-12-27 |
| 附加条件或意见 | ①E4 设备项按 DEC-P6-013 保持 BLOCKED/PLANNED、以 E3 仿真作为补充证据并保留缺口披露（含 002 仿真 SIM_FAIL、009 E3 报告完整但非 E4）；②接受 010/009 仿真轮外部物理音量漂移治理观测（`isolation_ok=false`/`runner_exit=1` 保留披露，不要求重跑）；③OQ-07（ADR-021 路线 A Accepted）、OQ-08 NOT COVERED、OQ-11 无 E4 实测值均保持 Open（关闭动作归负责人后续处置）；④复核 DEC-P6-013/014/015/016 与回归期测试确定性同步；⑤授权 `push origin p6/aec-bargein`，合并 `main` 另走 PR 单独批准；P7 入口条件（P6 验收通过）自此满足，P7 实施须走自身规格工单并独立门禁签字 |
