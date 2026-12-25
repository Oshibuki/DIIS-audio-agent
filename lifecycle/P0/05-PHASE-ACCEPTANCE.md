# P0 项目基线与只读调查 — Phase Acceptance

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [Acceptance Criteria](#acceptance-criteria) · [Exit Criteria](#exit-criteria) · [结论](#结论)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P0 |
| 阶段状态 | 已通过（人工批准，2026-12-25） |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P0 只读审计执行者） |
| 关联任务 | P0.1; P0.2; P0.3; P0.4 |
| 关联 ADR | ADR-010 至 ADR-016（见 [ADR 索引](../../adr/ADR-INDEX.md)） |
| 关联测试 | 文档审查（无独立 Test ID） |
| 相关 Commit | 基线 `35f6afa`（未 push）；P0 签字后本地完成 commit（hash 记录于 Issue #1 关闭评论与 P1 `01` 输入文件，不 push） |

## Acceptance Criteria

- [x] 六份报告齐全且每条结论有证据（EV-P0-001..007，链接 `raw/` 下带 SHA-256 清单的原始快照）
- [x] 仓库 git status 调查前后一致（外部 Chotu kit 仓库 porcelain 与 HEAD 逐字节一致；DIIS 自身仓库新增 P0 交付物属已批准偏差 DEV-P0-001/002）
- [x] OQ-01、OQ-02 已回答或标 BLOCKED（两者均已用本机实测/源码证据完整回答并在 `docs/13` 标已关闭；附带的资源缺口已转风险项与后续入口条件）

## Exit Criteria

- [x] 上述条件全部有证据
- [x] [Documentation Gate](../PHASE-GATES.md) 十项自检通过（执行者自检结果见下表；**不代表人工批准已完成**）

Documentation Gate 十项自检明细（自检依据 [PHASE-GATES.md](../PHASE-GATES.md)）：

| 序号 | 检查项 | 自检结果 | 证据 / 说明 |
|---|---|---|---|
| 1 | 交付文件齐全 | 通过（自检） | `evidence/p0/01`–`06` 六份报告、`RISK-REGISTER.md`（RK-01..RK-19）、`lifecycle/P0/00`–`06` 全部就位 |
| 2 | 必填字段无缺失 | 通过（自检） | 所有元数据表含执行者、关联任务/ADR/测试、Commit 与阶段状态；无「未指派」「本阶段尚未开始」残留 |
| 3 | 接口与代码一致 | 通过（自检） | P0 未写业务代码；源码报告中的接口签名逐行摘自本机 `ports.hpp`、`ltvox_tts.cpp`、`live8.h` 实读结果 |
| 4 | Test ID 真实存在 | 通过（自检） | P0 无独立 Test ID，报告未虚构测试 ID；`validate.py` 的 `test-references-exist` 校验通过 |
| 5 | 测试状态有证据 | 通过（自检） | 文档检查与只读命令均有原始输出或命令结果；未把历史外部报告（kit G6/G7）冒称 DIIS 测试 PASS；未实测项明确未标 PASS |
| 6 | 无未记录的架构变化 | 通过（自检） | 未改架构代码；事实修正与解释偏差全部记入 `04-DEVIATIONS-AND-DECISIONS.md` 和风险登记表 |
| 7 | 技术资料未过期 | 通过（自检） | 全部版本与快照采集于 2026-12-25 本机实时查询；发现过期旧假设（Lemonade、Claude/Codex 未装、`/tmp` 模型仍在、CV 有数字/英文句）均已在文档中更正 |
| 8 | 文档链接有效 | 通过（自检） | `validate.py` 的 `markdown-links-fences-headers` 检查通过（结果见 `03-TEST-REPORT.md`） |
| 9 | Roadmap 已更新 | 通过（自检） | 签字前 P0 曾标「待人工验收签字」；本次批准生效后已同步更新 `docs/10` P0 为「已通过」、P1 为「进行中」，及 `docs/16` 附录 P00 状态 |
| 10 | 下阶段 Handoff 完成 | 通过（自检） | [06-NEXT-PHASE-HANDOFF.md](06-NEXT-PHASE-HANDOFF.md) 已写明 P1 输入、事实修正点、待批准资源项与禁止事项 |

## 结论

**批准通过（APPROVED）**——项目负责人于 2026-12-25 在门禁确认问题中明确选择「批准通过并进入 P1」，本记录据此回填。

生效事项：
1. P0 Documentation Gate 通过，允许进入 P1 架构与接口冻结（仅文档审查与接口冻结，不含产品业务代码实现）；
2. 按约定执行 P0 本地 git commit（**不 push**），并在提交完成后关闭 GitHub Issue #1；
3. `docs/10` 中 P0 状态更新为「已通过」、P1 更新为「进行中」。

### 人工签字记录（由项目负责人填写）

| 项目 | 内容 |
|---|---|
| 验收结论 | 批准通过（APPROVED） |
| 签字人 | 项目负责人（chjlxxc，通过 WorkBuddy 门禁确认选项明确授权） |
| 签字日期 | 2026-12-25 |
| 附加条件或意见 | ①全程未 push；Chotu 等外部仓库保持零改动；②用户确认无 USB 声卡并要求修订验收口径，已立项 ADR-017 提出 Profile U/Profile V 分离方案（替代判据随 P1 审查及 P1 门禁签字最终生效），绝不伪造物理 USB 热插拔 PASS；③P4/P6/P11 所需 sherpa 头文件、WebRTC APM dev、`claude-agent-acp` 安装与 Magpie 启动/模型手动指定仍须按各阶段入口报批 |
