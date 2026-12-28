# P6 AEC 与 Barge-in — Next Phase Handoff

> 文档版本 0.5.0 ｜ 状态：已生效（P6 门禁 2026-12-27 人工签字通过） ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [交接给 P7](#交接给-p7)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-27 |
| 执行者 | AI 代理（P6-V1..V11 实施/收尾流水线） |
| 关联任务 | P6.1; P6.2; P6.3; P6.4; P6.5 |
| 关联 ADR | [ADR-004](../../adr/ADR-004-AEC-PROTECTED-BARGE-IN.md)、[ADR-009](../../adr/ADR-009-ROADMAP-GAPS.md)、[ADR-013](../../adr/ADR-013-LOCAL-CONTROL-AND-APPROVAL-UI.md)、[ADR-021](../../adr/ADR-021-AEC-ENGINE-ROUTE.md)，索引见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | 实施合并链至 `6d7bd0d`（`p6/aec-bargein`，已推送）；P6 门禁签字与状态同步随本提交 |

## 交接给 P7

状态：**交接已生效**——`lifecycle/P6/05-PHASE-ACCEPTANCE.md` 已于 2026-12-27 经项目负责人签字通过（APPROVED）；**P7 入口条件（P6 验收通过）已满足**。P7 须走自身规格工单并独立门禁签字后开工实现类切片。

| 项 | 内容 |
|---|---|
| 已完成 | P6.1–P6.5 全量实施：**AEC 引擎路线 A**（WebRTC APM `v1.3` 源码构建持久盘 prefix + `ApmAecProvider` 进程内适配器；`DIIS_BUILD_AEC` 默认 OFF 零 WebRTC 依赖）与路线 B POC-only 对照（`PwProbeAecProvider`，health 估计强制 `(estimated)`；ADR-021 Accepted、DEC-P6-003）；**参考信号链路**（设备写出瞬间 tee `AecReferenceTap`、`reference_generation` 绑定/旧代作废、`ReferenceGapDetector` 缺口 20 帧/200 ms 与 drift/discontinuity/reset/idle）；**门控与状态机**（`decideBargeIn` 纯函数 9 枚举 fail-closed 判决、docs/05 五态 `DISARMED/ARMED/CANDIDATE/STOPPING/SILENT`、双源 near-end 融合、`AecObservation` 五字段生产、gap 恢复 `resetAec` ≤3 次/分钟、provider 旧代证据拒绝）；**截流与最小 stop**（P5 sink fast-drain、`discarded_unwritten`/`drain_zero_frames` 账本恒等、`StopReceipt{playback_tx_id, accepted_ns, submitted_frontier}` 幂等、0600 UDS 控制面、Web 控制台 `src/playback/`、CLI `stop-cli.ts`）；**验收基础设施**（`diis_barge_in_harness`、外部回采 `LoopbackSilenceMonitor`、`brg-e4.sh`/驱动/分析、Profile V 与设备空闲门、zh-barge 130 takes 仿真语料与 40 条实录清单/录音脚本、E4 阈值/样本量冻结 `brg-e4-freeze.json`、软件仿真回路 `brg-e4-sim.sh` 与 `brg-e4-sim-freeze.json`）；**测试**：E3 `TEST-BRG-004/005/006` **PASS**（EV-BRG-004/005/006），E3 仿真补充 EV-BRG-SIM-001/002（非 E4），`lifecycle/P6/00`–`06` 收口、`docs/13` 台账与 OQ-07/08/11 更新、`docs/11`/矩阵 E3 回填、全量回归绿 |
| 未完成与已知问题 | **① E4 设备项未执行/未 PASS（签字确认接受 DEC-P6-013 仿真替代）**：负责人 2026-12-27 裁决「实际录制不便，用软件模拟」并签字 APPROVED（附条件：E4 缺口如实披露）；`TEST-BRG-003/007/008` 保持 **BLOCKED**，`TEST-BRG-001/002/009/010` 保持 **PLANNED / NOT RUN**；无 E4 实测值。② **E3 仿真遗留**（非 E4）：`TEST-BRG-002` 仿真 50/50 有效、漏检 0%，但检测 p95=**320.932 ms > 300 ms** 冻结线（8/50 慢例）→ 如实 `SIM_FAIL`，阈值未放宽；`TEST-BRG-009` E3 仿真报告完整（1740/1740 段有效、7200.609 s、1739 次误打断=869.43 次/小时、123 完整干扰循环，`SIM_PASS` 报告完整/无 PASS 阈值；DEC-P6-016 根因修复单代次参考缺口恢复；外部物理 sink 音量 `0.76→0.13` 漂移仅记治理观测、脚本隔离检查非零退出；非 E4），是否补 E4 实测归负责人后续处置；`TEST-BRG-010` 仿真报告完整（60/60 有效、漏检 1/60、SPL 仿真等效），非 E4。③ **OQ 现状**：`OQ-07` 已由 ADR-021 Accepted 决议（路线 A），OQ 表关闭动作归负责人后续处置；`OQ-08` 耳机低回声路径按 Q8 判 **NOT COVERED**（RK-18 无硬件，无虚拟节点替代），保持 **Open**；`OQ-11` 五项指标无 E4 实测值（仅冻结阈值与 E3 仿真参考），保持 **Open**。④ 回归期测试确定性同步：`diis_tts_tests` 单用例停驻点修复（DEC-P6-001 同族），48 例连跑 3 次 0 失败。⑤ **签字后已执行（2026-12-27）**：状态镜像四文件同步「P0–P6 已通过；P7–P13 未开始」、`docs/10` P6 行与 `docs/16` P06 行完成态、`#69/#7` 关闭、`p6/aec-bargein` 已推送；`main` 合并另走 PR 单独批准。 |
| 下阶段输入 | **P7 Playback 与 Delivery 入口**：① 本阶段留下的最小 stop 路径——`PlaybackControl`（`accept_stop`/`StopReceipt`/快照）、`PlaybackDrainGate` + `PipeWirePlaybackSink::trigger_cutoff`（fast-drain 截流）、`PlaybackSinkCore` 账本（`written`/`discarded_stale`/`discarded_unwritten`/`drain_zero_frames`/`drain_complete_ns`）、`src/playback/` 控制客户端与 Web 控制台（ADR-013 本地控制面）；② P3 冻结件 `PlaybackController`/`FrameRing`/`PipeWireDeviceBackend` 零改动，P7 按 [ADR-009](../../adr/ADR-009-ROADMAP-GAPS.md) 在其上扩展 **DeliveryLedger 结算（`TEST-DLV-001..006`）与 Playback Lease 多源仲裁**（P6 明确 Out of Scope）；③ 可组合件：`src/tts/`、`native/audio-worker/core/aec_*.{h,cpp}`/`barge_in_*.{h,cpp}`、`schemas/diis-v0.3.schema.ts` 冻结契约（`StopReceipt`/`AecObservation`/`TurnDecisionProvider`/`BargeInReason` 零改动）；④ 证据/工具链：`evidence/p6/`（EV-BRG-*、freeze、corpus、sim 汇总）、`scripts/acceptance/`（`brg-e4*`、`aec-poc-*`、`zh-barge-*`）、`docs/22`/`docs/23`、`lifecycle/P6/03`/`04`；⑤ 风险披露：RK-01（AEC 未完成 E4 实测）、RK-12（资源预算/E4 串行）、RK-18（耳机硬件缺位，OQ-08 NOT COVERED）；P7 若需真机长时/物理回采，沿用 Profile V 快照/还原、设备空闲门与只读音量纪律 |
| 更新清单 | 本切片已完成：`lifecycle/P6/00`/`01`/`02`/`03`/`04` 收口、`05` 送签稿、`06` 交接；`docs/13` EV-BRG-004/005/006 新增与既有 EV 状态/OQ-07/08/11 进展更新；`docs/11` 与 `tests/acceptance-test-matrix.md` TEST-BRG-004/005/006 回填 PASS（E3）；`evidence/p6/README.md` 索引；`scripts/finalize.py` 重建索引/追踪矩阵。**2026-12-27 签字后追加**：状态镜像四文件同步、`docs/10` P6 行与 `docs/16` P06 行、`lifecycle/P6` 00–06 状态改为已通过、`#69/#7` 关闭、`p6/aec-bargein` 推送 |

P7 实施提示（源自 P6 实现）：

1. **P7 扩展的是 Full Playback 事务，不要重写 P6 冻结/最小面**：`StopReceipt` 三字段、`PlaybackControl` 控制面协议、`PlaybackDrainGate` 截流触发接缝与账本列是 P6 已交付并验证的边界；Delivery Ledger 的 `HEARD/UNCERTAIN/UNHEARD` 结算与 `Playback Lease` 多源仲裁是新增能力（ADR-009），P3 冻结件接口不变、沿 P6「新增件/可组合」先例。
2. **accepted 与物理静音是两个独立事实**：`StopReceipt.accepted_ns` 与 `physical_silence`（外部回采确认）绝不合并；`PlaybackControl::record_physical_silence` 只记录观测事实，不允许由 stop 自动合成静音。P7 结算边界段（UNCERTAIN）须以独立观测/账本为准，不得拿 accepted 当 heard。
3. **账本恒等式与代次过滤是 P7 的基座**：`submitted = written (ledger rows) + discarded_stale_frames + discarded_unwritten`，`written` 行只在设备写出瞬间产生、游标稠密；`discarded_unwritten` 为汇总列（非行字段）。P7 结算/审计须保持同一口径并在新增列/扩展时保持旧恒等式可复算。
4. **P6 单源（TTS）假设不变**：P6 门控/截流只覆盖单播放源场景；P7 多源仲裁须自行定义 Lease 持有者与代次隔离，不破坏 P6 的 `reference_generation`/`reverse_generation` 判定（`REVERSE_GENERATION_MISMATCH` 仍 fail-closed）。
5. **E4 缺口是跨阶段已知问题**：P6 的 E4 实测（001/002/003/007/008/009/010）与 OQ-11 实测值仍未补齐；P7 如做 `TEST-DLV-005/006` 等物理回采/目标机项，需负责人设备时间窗与真实延迟基线，禁止用 E3 仿真数字冒充 E4；OQ-08 硬件缺位（RK-18）同受影响。若 P12 汇总稳定性指标，须把 P6 E4 缺口一并回溯处置。
6. **运行纪律与诚实性**：E4/设备测量串行、只读音量快照、Profile V 路由还原、残留核对、不写持久音频配置、不把 E3 当 E4；PTY/子进程回收与临时目录清理沿用 `guard-no-orphan-services` 与现有 harness 清理纪律。
