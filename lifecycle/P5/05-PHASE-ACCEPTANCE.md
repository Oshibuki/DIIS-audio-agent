# P5 TTS Provider — Phase Acceptance

> 文档版本 0.5.0 ｜ 状态：已通过（人工批准，2026-12-26） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [Acceptance Criteria](#acceptance-criteria) · [Exit Criteria](#exit-criteria) · [已验事实清单](#已验事实清单) · [待负责人动作](#待负责人动作) · [结论](#结论) · [人工签字记录](#人工签字记录由项目负责人填写)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P5 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | WorkBuddy AI（P5-V1..V13 实施工单代理；盲听 MOS 与选型裁决为项目负责人本人） |
| 关联任务 | P5.1; P5.2; P5.3; P5.4 |
| 关联 ADR | [ADR-020](../../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md)，索引见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-TTS-001, TEST-TTS-002, TEST-TTS-003, TEST-TTS-004, TEST-TTS-005, TEST-TTS-006, TEST-TTS-007 |
| 相关 Commit | V1..V12 合并链 `3955877`..`fdca642` + 评审修复 A `f33ff45`/B `ec26ddb`（见 [02-IMPLEMENTATION-LOG.md](02-IMPLEMENTATION-LOG.md) 切片索引）；V13 合入 `d78f751`，评审后环境护栏 `087d737`，签字与状态同步随本提交，`p5/tts-provider` 已推送 |

> **本文件为已签字的验收记录**：AI 完成全部可自动化与可留痕的门禁自检并如实列出事实与缺口后送签；项目负责人于 2026-12-26 签字（APPROVED，见「人工签字记录」），关闭 #55/#6 与 push 均经其明确授权。

## Acceptance Criteria

- [x] TEST-TTS-001..007 PASS（[03-TEST-REPORT.md](03-TEST-REPORT.md)、[docs/11](../../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)、[tests/acceptance-test-matrix.md](../../tests/acceptance-test-matrix.md)）
  - TEST-TTS-001 **PASS（E4）**：[EV-TTS-003](../../evidence/tts/EV-TTS-003.md)，N=30 首包 p50=3.33 ms、p95=4.96 ms ≤ 冻结阈值 1.0 s（DEC-P5-007 跑分前冻结；修复轮 P1-8 重跑并补齐 docs/21 表 2 必含列）
  - TEST-TTS-002 **PASS（E4）**：[EV-TTS-005](../../evidence/tts/EV-TTS-005.md)，快/慢三场景 `peak_staged≤200` 帧、`dropped=0`、快合成欠载=0（DEC-P5-004 修订口径，慢合成欠载 676 帧如实记录）
  - TEST-TTS-003 **PASS（E3）**：[EV-TTS-010](../../evidence/tts/EV-TTS-010.md)，未提交窗口旧 revision 提交数=0、已发 audio 后替换拒绝（ctest + 契约 Mock/真实双路径）
  - TEST-TTS-004 **PASS（E4）**：[EV-TTS-006](../../evidence/tts/EV-TTS-006.md)，连续采样 2,518 次前沿违例=0
  - TEST-TTS-005 **PASS（E3）**：[EV-TTS-009](../../evidence/tts/EV-TTS-009.md)，cancel resolve 后零后续块与零后续 `TtsEvent`、正常取消 `-15` 不映射 `UNAVAILABLE`（DEC-P5-005）
  - TEST-TTS-006 **PASS（E4）**：[EV-TTS-004](../../evidence/tts/EV-TTS-004.md)，24k/48k 协商重采样实播时长误差 0.0000%/0.0000% ≤1%，无变速/无杂音客观旁证齐（主观听感留人工复核位）
  - TEST-TTS-007 **PASS（E4）**：[EV-TTS-007](../../evidence/tts/EV-TTS-007.md)，双独立 OS 进程段边界 `playback_generation` 切换，按**设备写出时刻**账本（P0-1 修正口径）新旧代重叠样本三轮均=0、注入下零泄漏零残留
- [x] 全量回归绿（#68 于 `fdca642` 复跑，2026-12-26）：`npm run check` TOTAL_FAIL 0；`test:native` 9/9、`test:native:pipewire` 9/9、`test:native:model-services` 12/12（`diis_tts_tests` 46 例 0 失败）；`test:contract` 120 pass/0 fail/6 skipped（skip 为目标机 opt-in）；`demo:tts` OK；目标机 `test:ltvox:target` 3/3、`test:tts:playback:target` PASS（数字与口径见 [03-TEST-REPORT.md](03-TEST-REPORT.md)）
- [x] 音质与选型评估收口（非 TEST ID 口径）：负责人本人 160 条响度归一盲听（[EV-TTS-008](../../evidence/tts/EV-TTS-008.md)，人工盲听，与 E3/E4 分道）；docs/21 必含表全集定稿 [P5-V12-QUALITY-REPORT.md](../../evidence/tts/P5-V12-QUALITY-REPORT.md)；OQ-12 TTS 侧选型裁决登记 [DEC-P5-010](04-DEVIATIONS-AND-DECISIONS.md)（主推荐 `ltvox-03`，MeloTTS 定位 P10 备用切换候选）
- [x] 偏差与决策全部留痕：DEC-P5-001..010 齐目（[04-DEVIATIONS-AND-DECISIONS.md](04-DEVIATIONS-AND-DECISIONS.md)）
- [ ] **人工签字**：待项目负责人复核（本项 AI 不勾选、不代签）

## Exit Criteria

- [x] 上述条件全部有证据（[03-TEST-REPORT.md](03-TEST-REPORT.md)、[docs/11](../../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)、[docs/13](../../docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md) 台账 `EV-TTS-001..010`、`evidence/tts/`）
- [x] [Documentation Gate](../PHASE-GATES.md) 十三项执行者自检通过（下表；**门禁放行以负责人签字为准**）

Documentation Gate 十三项自检明细（#68 于 `fdca642` + 本收尾提交核验）：

| # | 门禁项 | 自检结果 | 依据 |
|---|---|---|---|
| 1 | 交付文件齐全 | 通过（自检） | `native/services/tts-ltvox/`（`diis-tts-ltvox-service`、`LtVoxEngine`/`FakeTtsEngine`/`ITtsEngine` 接缝、重采样、selfcheck）、`src/tts/`（`provider.ts`/`spawn.ts`/`protocol.ts`/`config.ts`）、`native/audio-worker/`（`pipewire_playback_sink`、`playback_driver`、`tts_playback_harness`）、`scripts/acceptance/tts-e4-*.sh` 一键 E4 族与 `tts-eval-*` 评估族、`evidence/tts/EV-TTS-001..010.md` + 定稿报告两份、`lifecycle/P5/00`–`06` |
| 2 | 必填字段无缺 | 通过（自检） | `00`–`06` 元数据齐全（送签稿执行者/Commit/日期已回填；「人工签字」栏已由项目负责人于 2026-12-26 回填 APPROVED） |
| 3 | 接口与代码一致 | 通过（自检） | 五个冻结 JSON Schema 与 `schemas/diis-v0.3.schema.ts` 公开签名零改动（P3/P2 冻结件仅既有纪律内行为）；`docs/20` 控制面消息表/状态机/capabilities/重采样口径与实现逐字对齐（评审修复 A P1-3..P1-6、P2-12 收口线上字段与文档一致）；`mock-tts.ts` 仅 `final` 一处语义修正 + 评审对齐 |
| 4 | Test ID 真实存在 | 通过（自检） | 未新增/未编造 Test ID；`validate.py` `test-ids-unique`（84）与 `test-references-exist` PASS |
| 5 | 测试状态有证据 | 通过（自检） | TEST-TTS-001..007 全 PASS，E4（001/002/004/006/007→EV-TTS-003..007）与 E3（003/005→EV-TTS-009/010）分道标注；EV-TTS-001/002/008 显式声明非 TEST 判据；矩阵状态列单 token 与 docs/11 leading token 一致（`matrix-status-single-token`/`matrix-vs-spec-status` PASS） |
| 6 | 无未记录的架构变化 | 通过（自检） | ADR-020 + DEC-P5-001..010 全留痕；P3 播放缺口由 DEC-P5-004/ADR-020 决策 7 记录并以 E4 验证；评审修复 A/B 范围在 `02` 日志逐条登记 |
| 7 | 技术资料未过期 | 通过（自检） | 上游 LtVox pin `811d669`、sherpa 1.13.8、模型 sha256 均在本轮复跑中复核；外部资料引用不超过 90 天窗口（P5 规格 2026-12-26 基线） |
| 8 | 链接有效 | 通过（自检） | `validate.py` `markdown-links-fences-headers` PASS（250+ 文件）；`scripts/finalize.py` 重建 `docs/00-DOCUMENT-INDEX.md` 与 `traceability/DOCUMENT-TRACEABILITY.md` 无缺失 |
| 9 | Roadmap 已更新 | 通过（自检） | `docs/10` P5 行维持「进行中」（签字前不改完成态，符合阶段状态同步规则）；P6 入口条件说明保留 |
| 10 | Handoff 完成 | 通过（自检） | [06-NEXT-PHASE-HANDOFF.md](06-NEXT-PHASE-HANDOFF.md) 按 P6 入口条件填写 |
| 11 | 阶段状态同步 | 通过（自检） | 四镜像「当前阶段状态：」行逐字一致且维持「P5 进行中」口径（P5 未签字，**不得**提前镜像为完成态）；`phase-status-sync`/`no-stale-status-phrases` PASS |
| 12 | 证据台账与证据记录一致 | 通过（自检） | `evidence-ledger-covers-records`/`evidence-references-exist` PASS；`docs/13` 已登记 EV-TTS-001..010；矩阵/docs/11/03 报告中 EV 引用全部落为真实记录文件（无「待回填」残留） |
| 13 | 无硬编码用户家目录路径 | 通过（自检） | `no-hardcoded-user-home-paths` PASS；证据 JSON 路径以 `<EVAL_ROOT>`/`<UPSTREAM_DIR>` 等占位符入库；E4 preflight 走 `LTVOX_*` 环境变量 + XDG 回退（评审修复 B P1-7） |

## 已验事实清单

**E4（目标机实测，五判据 + 两条自测）**
1. 首包延迟（EV-TTS-003）：阈值 1.0 s 跑分前一次性冻结（`raw/p5-v8-e4/threshold-freeze.json`，DEC-P5-007），N=30 p50=3.33/p95=4.96 ms；在线 RTF 均值 0.0092、服务 PSS 峰值 5,187 kB、RSS HWM 8,412 kB。
2. 暂存水位（EV-TTS-005）：三场景 `peak_staged` 200/200/18 ≤200 帧、`ring_dropped=0`；快合成播放欠载=0；慢合成 0.5x 受控 pace 欠载 676 帧如实记录（DEC-P5-004）。
3. 播放前沿（EV-TTS-006）：2,518 次 ~5 ms 连续采样三路互证违例=0；账本 1,502 行首尾相接不越已 stage 边界。
4. 格式协商（EV-TTS-004）：24k/48k 服务出口重采样时长误差 0.0000%/0.0000%，引擎确定性 sha256 逐字节一致，包络相关 0.9994/1.0。
5. 双实例切换（EV-TTS-007）：写出时刻账本口径下新旧代写出窗口重叠样本=0、逐行旧代写出=0（基线/cancel/kill -9 三轮，86 项机器检查全真）；进程/scratch/memfd 隔离机器核对通过。
6. 证据构建基线：E4 数字产自 fix-b 分支构建（`97b0a18`..`39861ad` 区间），评审修复 A/B 为计数器/校验/工具链增量不改时序语义；001/007 已含修复轮重跑（DEC-P5-008）；`fdca642` 合并后目标机 opt-in 冒烟复跑一致（03 报告）。

**E3（CI/开发机自动化）**
7. TEST-TTS-003（EV-TTS-010）与 TEST-TTS-005（EV-TTS-009）判据全满足；#68 复跑 ctest `diis_tts_tests` 46 例、契约 120 pass/0 fail 全绿。
8. 看门狗/负码逐码映射/崩溃韧性（V4，超时区间断言不入矩阵）、重采样确定性（V6）、参数校验与白名单（V1/V2）随全量回归复跑通过；`npm run check` TOTAL_FAIL 0。

**人工（负责人本人，非 TEST 判据）**
9. 160 条响度归一盲听评满 160/160，MOS：ltvox-01 3.55 / ltvox-02 3.77 / ltvox-03 **4.40** / melotts 3.90；解盲校验盲序与 mapping sha256 一致（EV-TTS-008）。
10. OQ-12 TTS 侧选型裁决（DEC-P5-010）：主推荐 `ltvox-03`（style=1）；MeloTTS 定位 P10 备用切换候选。

**留待人工复核位（不阻塞机器判据，签字时请一并确认处置）**
- 盲听 23 条 ≤2 分低分根因：现为「起草待复听」口径（`blind-mos-summary.md` 根因列，分数未改动）。
- 答题表签署位与音质报告人工联署（`blind-answer-sheet.md` 汇总区）。
- E4-006/007 的主观听感（用户音量 ~5% 限制，客观代理全绿）。

## 待负责人动作

1. **复听确认** 23 条 ≤2 分低分根因（起草口径转正或修订）；如认可现状亦请明示。
2. **签署盲听答题表汇总区**（听评人/日期），确认 160 条分数归属。
3. **复核 DEC-P5-001..010**，尤其 DEC-P5-004/005 判据修订与 DEC-P5-010 选型裁决。
4. **OQ-12 关闭裁决**：TTS 侧已收口、ASR 侧已复核，OQ-12 当前保持 **Open**（关闭时机与动作归负责人）。
5. **门禁签字**：~~在本文件「人工签字记录」栏回填 APPROVED/附条件/驳回；通过后关闭 GitHub issue #55（spec）、#6（追踪）、#67、#68。~~ **已执行（2026-12-26）**：负责人指示「push 吧，#55/#6签字关」，签字栏已回填 APPROVED；#67/#68 已按工单惯例先行关闭，#55/#6 随本提交关闭。
6. **push 审批**：~~`p5/tts-provider` 与 `p5/v13` 收尾提交均未 push；合并与 push 由负责人另行批准（main 走 PR）。~~ **已批准（2026-12-26）**：本提交随签字推送 `p5/tts-provider`；合并至 `main` 另走 PR 单独批准。

## 结论

**已通过（APPROVED，人工批准，2026-12-26）**——送签稿核验事实（上两节）经项目负责人审阅并签字；盲听低分根因复听、答题表联署与 OQ-12 关闭动作按签字意见保留为负责人后续处置，不阻塞阶段放行。#55（spec）与 #6（追踪）随签字关闭；`p5/tts-provider` 获授权 push，`main` 合并另走 PR。

### 人工签字记录（由项目负责人填写）

| 项目 | 内容 |
|---|---|
| 验收结论 | 批准通过（APPROVED） |
| 签字人 | 项目负责人（chjlxxc，通过 omp 会话明确指示「push 吧，#55/#6签字关」，2026-12-26） |
| 签字日期 | 2026-12-26 |
| 附加条件或意见 | ①确认 `TEST-TTS-001..007` 全部 PASS 与 E3/E4/人工三口径分道（EV-TTS-001..010）；②确认 DEC-P5-001..010，尤其 DEC-P5-004/005 判据修订与 DEC-P5-010 选型裁决（主推荐 `ltvox-03`，style=1；MeloTTS 定位 P10 备用候选）；③盲听 23 条低分根因复听与答题表联署留负责人后续补位，OQ-12 整体保持 Open（关闭动作归负责人）；④授权 `push origin p5/tts-provider`，合并至 `main` 另走 PR 单独批准；P6 入口条件（P4+P5 双签字）自此满足，P6 实施须走自身规格工单并独立门禁签字 |
