# 文档生命周期管理

> 文档版本 0.3.3 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[十五类文档](#十五类文档) · [阶段闭环](#阶段闭环) · [状态词汇](#状态词汇) · [Documentation Gate](#documentation-gate) · [阶段结束必更新](#阶段结束必更新) · [阶段状态同步](#阶段状态同步) · [Evidence 规则](#evidence-规则) · [切片收尾清单](#切片收尾清单)

## 十五类文档

| 类别 | 代表文件 | 生成阶段 | 更新责任 |
|---|---|---|---|
| 项目定义 | README | P0 前 | 技术文档负责人 |
| 需求 | docs/01 | P1 | 架构师 |
| 研究与证据 | docs/02、13、evidence/ | P0 起持续 | 各阶段执行者 |
| 架构设计 | docs/04-08、adr/ | P1 起 | 架构师 |
| 接口契约 | docs/03、schemas/ | P1-P2 | 架构师 |
| 阶段计划 | Pxx/00、01 | 阶段开始 | 阶段负责人 |
| 实施记录 | Pxx/02、04 | 每次改动 | Coding Agent |
| 测试规范 | docs/11、tests/ | P1，各阶段细化 | QA |
| 测试报告 | Pxx/03 | 测试执行后 | QA |
| 性能测量 | evidence/performance | P4 起，P12 汇总 | DevOps |
| 安全 | docs/12 | P1，P11、P13 复审 | 安全负责人 |
| 部署运维 | P13 生成 | P13 | DevOps |
| 用户文档 | P13 生成 | P13 | 文档负责人 |
| 发布 | Release Notes | P13 | 发布负责人 |
| 交接 | Pxx/06 | 阶段结束 | 阶段负责人 |

时机矩阵见 [DOCUMENT-LIFECYCLE-MATRIX](../lifecycle/DOCUMENT-LIFECYCLE-MATRIX.md)，门禁见 [PHASE-GATES](../lifecycle/PHASE-GATES.md)。

## 阶段闭环

Phase Plan → Input Review → Implementation → Log → Automated Tests → Device Tests → Evidence → Documentation Gate → Acceptance → Handoff。未过 Exit Criteria 不得标记 Completed。

## 状态词汇

文档：Draft、Template、Planned、In Review、Approved、Superseded。测试：仅 PLANNED、NOT RUN、BLOCKED、FAIL、PASS。

## Documentation Gate

1 交付齐全；2 必填字段无缺；3 接口与代码一致；4 Test ID 真实存在；5 测试状态有证据（`tests/acceptance-test-matrix.md` 状态列只能是单一 token，且与 `docs/11` 结果状态 leading token 一致，由 `validate.py` 的 `matrix-status-single-token` / `matrix-vs-spec-status` 强制）；6 无未记录架构变化；7 技术资料未过期（外部资料超过 90 天或模型变更须复查；Gemini 每阶段开始复查）；8 链接有效；9 Roadmap 已更新；10 Handoff 完成；11 阶段状态同步（见下节，由 `validate.py` 强制校验）；12 证据台账与证据记录一致（`validate.py` 的 `evidence-ledger-covers-records` / `evidence-references-exist`）；13 无硬编码用户家目录路径（`validate.py` 的 `no-hardcoded-user-home-paths`，ADR-016）。本清单项数由 `validate.py` 的 `gate-item-count-sync` 与 `lifecycle/PHASE-GATES.md` 强制一致，活跃文档不得引用旧项数（P0/P1 历史留痕除外）。

## 阶段结束必更新

README、Roadmap、Document Index、Traceability Matrix、Evidence Ledger、Open Questions、ADR Index、下一阶段 Handoff。聊天记录不是知识来源。

## 阶段状态同步

**规则（2026-12-25 立项，P2 起强制）**：每阶段门禁签字通过（以及每次阶段状态发生变化，如进入下一阶段、阶段 BLOCKED/偏差放行）时，必须在**同一提交内**同步更新全部「状态镜像文件」，禁止只更新 Roadmap 而让 README、`docs/14`、`AGENTS.md` 等入口文档停留在旧阶段，导致后续 Coding Agent 或人工误判当前阶段。

- **状态镜像文件（权威集合）**：`docs/10-ROADMAP-AND-WBS.md`（阶段状态表与总览说明）、`README.md`（当前状态节）、`docs/14-CODING-AGENT-HANDOFF.md`（当前状态节）、`AGENTS.md`（当前阶段说明）；以及 `docs/16` 附录 Issue 映射、`docs/13` Evidence Ledger / Open Questions、`docs/11` 与 `tests/acceptance-test-matrix.md` 的测试结果状态。
- **单一事实源写法**：每个状态镜像文件须含一行规范状态行 `> 当前阶段状态：...`（以 `当前阶段状态：` 起头），全部镜像文件的该行文字必须**逐字一致**，描述已通过阶段、进行中阶段与未开始阶段。任一阶段状态变动时先定稿该行，再复制到全部镜像文件。
- **自动化强制**：`scripts/validate.py` 的 `phase-status-sync` 检查四份核心状态镜像文件的规范状态行必须存在且完全一致，`no-stale-status-phrases` 检查 README/`docs/14` 不得残留已知过期措辞（如「P0–P13 未开始」「P0 未执行」「所有阶段状态：未开始」）。任一失败即 `TOTAL_FAIL > 0`，Documentation Gate 第 11 项不通过，不得放行下一阶段。
- **责任与时机**：阶段执行者在门禁收尾时更新，`finalize.py` + `validate.py` 验证通过后随该阶段门禁材料一起提交；人工签字是放行的最终条件，但状态同步是签字的**前置检查项**而非事后补做。

## Evidence 规则

E0 假设；E1 官方文档/声明；E2 源码静态证据；E3 自动化测试；E4 目标设备实测。E1/E2 不得代替 E4。记录格式见 [模板](../templates/EVIDENCE-RECORD-TEMPLATE.md)。

## 切片收尾清单

每完成一个 P4/P5 切片（单点交付，不等阶段门禁）按序做，单一入口：

1. 同步 `lifecycle/P*/00-PHASE-PLAN.md`、`02-IMPLEMENTATION-LOG.md`、`03-TEST-REPORT.md`、`04-DEVIATIONS-AND-DECISIONS.md`（`finalize.py` 不改 `lifecycle/` 的状态与测试结果，必须手改）。
2. 若门禁/阶段状态变动，按「阶段状态同步」更新全部状态镜像文件的规范状态行。
3. 按 `CODING_STANDARDS.md` 做两轴评审（Spec 轴：逐条对照切片 issue 验收条件；Standards 轴：`CODING_STANDARDS.md`），在 commit **之前**修复全部阻塞项与硬违规。
4. 跑 `scripts/finalize.py`（索引与追踪矩阵）与 `npm run check`（含 `validate.py`：Schema、链接、Test ID、硬编码家目录路径、证据台账/引用、验收矩阵状态列单 token、门禁项数一致）。
5. 按 `docs/agents/issue-tracker.md` 评论并关闭对应 issue；说明是否已 push。
6. commit 后按需要 push（push 需用户批准，main 走 PR）。
