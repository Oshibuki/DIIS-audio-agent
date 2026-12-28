# P6 AEC 与 Barge-in — Input and Dependencies

> 文档版本 0.5.0 ｜ 状态：已通过（人工批准，2026-12-27） ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [输入](#输入) · [依赖](#依赖) · [入口裁决与授权记录](#入口裁决与授权记录) · [Entry Criteria](#entry-criteria) · [审查结果](#审查结果)

## 元数据

| 字段 | 值 |
|---|---|
| 阶段 | P6 AEC 与 Barge-in |
| 泳道 ID | PHASE-6-AEC-BARGE-IN |
| 状态 | 已通过（人工批准，2026-12-27；入口裁决与依赖已满足，实施/回归完成，签字记录见 [05](05-PHASE-ACCEPTANCE.md)） |
| 集成分支 | `p6/aec-bargein`（基点 `ce1b0a4` = P5 签字 tip；合并链至 `6d7bd0d`，已推送） |

## 输入

- `docs/04` 能力矩阵（AEC 能力行）、`docs/05` Protected Barge-in 状态机（DISARMED/ARMED/CANDIDATE/STOPPING/SILENT）与 stop/前沿语义、`docs/09` 端到端延迟预算（barge-in 响应、声学回声消除、静音确认行）。
- `docs/11` `TEST-BRG-001..010`（判据原文已冻结，见 `scripts/_data.py:53-62`）；P6 规格只做判据细化与 E3/E4 分道标注，不改 ID、不重命名（AGENTS.md 硬规则）。
- `schemas/diis-v0.3.schema.ts`：`AecHealth`（:57）、`NearEnd`（:58）、`AecObservation`（:59-66）、`AECProvider`（:67-72）、`BargeInReason`（:181-183）、`TurnDecisionProvider`（:184-187）、`StopReceipt`（:195-200）——全部冻结，P6 实现不改签名。
- `adr/ADR-004`（保护性插话规则 Accepted；AEC 选型 Proposed 留 P6 POC 终裁）、ADR-009（最小 stop/前沿回执归 P6）、ADR-013（P6 拥有 Web 控制台）、ADR-005、ADR-020 决策 7（Lease/交付账本边界）。
- `docs/13`：OQ-07（AEC 引擎路线）、OQ-08（耳机路径，RK-18 硬件限制）、OQ-11（五项实测指标）、RK-12/13/18。
- `lifecycle/P5/06-NEXT-PHASE-HANDOFF.md` P6 实施提示 7 条。
- 事实底稿（编制期采集，仓库外）：`~/CodeBuddy/DIIS-p6-notes/10-p6-frozen-constraints.md`、`20-p6-code-surface.md`。

## 依赖

P4, P5（均已于 2026-12-26 人工签字通过，入口条件满足）。P5 交付可组合件：`pipewire_playback_sink`、`PlaybackSinkCore`（generation 过滤 + 写出账本 `wts_ns`）、`BackpressureSubmitter`（200 帧水线）、`tts_playback_harness`；P3 冻结件 `PlaybackController`/`FrameRing` 只组合不改（截流方案见入口裁决 Q5）。

## 入口裁决与授权记录

2026-12-26 质询轮（Round 1–3）与项目负责人确认，全部裁决如下（Q9/Q10 依负责人「按推荐执行」常任授权记录，签字期可复核推翻）：

| # | 裁决 | 结论 |
|---|---|---|
| Q1 | AEC 依赖授权 | **POC 先行**：用系统已装 `libpipewire-module-echo-cancel.so` 做对照 POC（OQ-07 数据说话）；**预批**源码构建 `libwebrtc-audio-processing`（免 sudo、产物放持久盘、不污染目标机）；`sudo apt install libwebrtc-audio-processing-dev` 仅作构建失败后备，届时单独再批 |
| Q2 | zh-barge 素材计划 | 素材**计划**随规格基线一并批准；**实录时间窗**到 P6.5 切片时另行确认（外放出声，设备独占串行，同 P5 E4 纪律） |
| Q3 | 规格文档面 | 三件套：`docs/22`（AEC 与 Protected Barge-in 设计）+ `docs/23`（barge-in 测试规范）+ `ADR-021`（AEC 引擎路线裁决，Proposed → POC 数据后 Accepted） |
| Q4 | 阈值冻结纪律 | 沿用 P5 口径：正式跑分**前**冻结阈值与测量方法（DEC-P6-00x 登记、时间戳先于数据）、smoke 只定量级不计分、未达即 FAIL 如实登记 |
| Q5 | TEST-BRG-008 截流方案 | **(a) sink 层截流模式**：stop 触发后 sink 停止从 ring 取帧、零填充至排空，账本如实记 `discarded_unwritten`；P3 冻结件零改动（新 TU/新模式，沿 P5 先例）；008 判据 250ms 线不动，实测口径 = 截流启用后 stop accepted → 外部回采静音点 |
| Q6 | P6/P7 边界 | 按 ADR-009 最小口径：P6 = 单源（TTS）播放 + 门控状态机 + `StopReceipt` 最小回执 + Web 控制台（ADR-013）；DeliveryLedger/HEARD 结算（TEST-DLV）与 Playback Lease 多源仲裁 **Out of Scope 留 P7** |
| Q7 | E4 长时用例样本量 | 001 = 3×10min 三轮独立记账；009 = ≥2h 连续播放 + 干扰语料循环（干扰源与 zh-barge 同批实录，不入库）；010 = 3 音量 × 2 距离 × 10 句 = 60 次插话矩阵；样本量数字进规格冻结文件 |
| Q8 | OQ-08 处置 | 判 **NOT COVERED**（沿 P3 Profile U 先例），OQ-08 保持 Open 留待硬件；不做虚拟节点替代（E3 不冒充 E4）；采购 USB 声卡/耳机为负责人可选动作，不阻塞 P6 主线 |
| Q9 | zh-barge 40 条分布 | 20 真插话句（指令/疑问/短词，多距离音量）+ 10 非语音干扰（咳嗽/键盘/杯碰/门声）+ 10 背景人声/电视循环；010 矩阵用其中 10 条真插话句 × 3 音量 × 2 距离 |
| Q10 | 阈值数值 | docs/11 Proposed 值冻结为 PASS 线：001 ≤1 次/10min、002 漏检 ≤10% 且 p95≤300ms、007 p95≤50ms、008 p95≤250ms；009/010 按 docs/11 字面为统计报告项（冻结报告格式+样本量，不另设阈值）；OQ-11 五指标有 Proposed 对应者随之冻结，无者登记为观测报告项 |

构建开关模式：`DIIS_BUILD_AEC` 默认 OFF + `pkg_check_modules(libwebrtc-audio-processing-1)`，同构 P5 `DIIS_BUILD_LTVOX_TTS` 先例；POC 对照路线用系统 PipeWire 模块（零新依赖）。

## Entry Criteria

- [x] 前置阶段验收记录为通过（P4、P5 均 2026-12-26 人工签字 APPROVED，见各自 `lifecycle/P*/05`）
- [x] 输入可访问且版本已记录（上列全部文件与冻结 schema 行号核对在案；事实底稿两份已落盘）
- [x] 所需授权已获书面批准或确认不需要（Q1：POC 零授权 + 源码构建预批；Q2：素材计划随规格批；sudo apt 后备未批、需要时单独再批；实录不入库）

## 审查结果

入口裁决 2026-12-26 记录完毕；规格基线（docs/22/23 + ADR-021）经 spec #69 发布并实施。

**OQ 指向（#80 收尾核对，2026-12-27）**：

- **OQ-07（AEC 引擎路线）**：已由 [ADR-021](../../adr/ADR-021-AEC-ENGINE-ROUTE.md) Accepted 决议（路线 A 进程内 WebRTC APM，DEC-P6-003；POC 数据见 `evidence/p6/EV-BRG-POC-001.md`）；负责人 2026-12-27 签字通过 P6 门禁并确认路线 A 终裁；OQ 表关闭动作按 P5 先例归负责人后续处置（不阻塞放行）。
- **OQ-08（耳机低回声路径）**：按入口裁决 **Q8 判 NOT COVERED**（RK-18 无 USB 声卡/耳机载体，无虚拟节点替代、E3 不冒充 E4），保持 Open 留待硬件；本阶段不虚报覆盖。
- **OQ-11（五项指标实测值）**：Proposed 阈值已按 DEC-P6-005/008/009/010 数据前冻结（001/002/007/008 冻结值，009/010 统计报告项）；**E4 未实测**（TEST-BRG-003/007/008 BLOCKED、001/002/009/010 PLANNED / NOT RUN，DEC-P6-013 负责人裁决软件仿真替代实录）；E3 仿真仅作补充参考（EV-BRG-SIM-001/002），不冒充 E4 实测值，OQ-11 保持 Open。
