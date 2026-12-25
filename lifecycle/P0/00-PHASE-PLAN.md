# P0 项目基线与只读调查 — Phase Plan

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [目标](#目标) · [任务](#任务) · [交付物](#交付物) · [风险](#风险) · [本阶段文档](#本阶段文档)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P0 |
| 阶段状态 | 已通过（2026-12-25 人工签字批准） |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P0 只读审计执行者） |
| 关联任务 | P0.1; P0.2; P0.3; P0.4 |
| 关联 ADR | ADR-010; ADR-011; ADR-012; ADR-013; ADR-014; ADR-015; ADR-016（见 [ADR 索引](../../adr/ADR-INDEX.md)） |
| 关联测试 | 文档审查（无独立 Test ID） |
| 相关 Commit | 基线 `35f6afa`（未 push）；P0 交付物已在人工签字批准后做本地提交（不 push） |
| 追踪 Issue | [GitHub Issue #1](https://github.com/Oshibuki/DIIS-audio-agent/issues/1)（人工签字后已关闭，本地 commit 未 push） |

## 目标

确认实际环境和工程条件，不修改任何现有项目（外部 Chotu 仓库与系统配置严格零修改；DIIS 仓库仅写 P0 交付与登记文档，见 [04-偏差与决策](04-DEVIATIONS-AND-DECISIONS.md)）。

## 任务

- [x] 调查 OS、Kernel、PipeWire、音频设备
- [x] 调查 CPU、RAM、GPU、网络
- [x] 审计现有仓库（含 Chotu，只读）
- [x] 盘点依赖与许可证、可用模型和服务

## 交付物

- [x] 环境调查报告：[01-ENVIRONMENT-REPORT.md](../../evidence/p0/01-ENVIRONMENT-REPORT.md)
- [x] 源码调查报告：[02-SOURCE-AUDIT-REPORT.md](../../evidence/p0/02-SOURCE-AUDIT-REPORT.md)
- [x] 依赖与许可证报告：[03-DEPENDENCY-AND-LICENSE-REPORT.md](../../evidence/p0/03-DEPENDENCY-AND-LICENSE-REPORT.md)
- [x] 硬件能力报告：[04-HARDWARE-CAPABILITY-REPORT.md](../../evidence/p0/04-HARDWARE-CAPABILITY-REPORT.md)
- [x] 风险登记表：[RISK-REGISTER.md](RISK-REGISTER.md)（及 [05-RISK-ASSESSMENT-REPORT.md](../../evidence/p0/05-RISK-ASSESSMENT-REPORT.md) 分析说明）
- [x] 项目基线：[06-PROJECT-BASELINE.md](../../evidence/p0/06-PROJECT-BASELINE.md)

## 风险

已识别的环境与外部资产风险全部登记于 [RISK-REGISTER.md](RISK-REGISTER.md)（RK-01..RK-19，状态均 Open；RK-18 的验收口径修订路线已由用户选定并立项 ADR-017）。原预案「无仓库访问权」未发生（本机对 kit 与 LtVox 上游均有只读权限）；「环境与假设不符」已实际发生并如实记录（Chotu 无 CMake、预存脏工作区、`/tmp` 模型与 sherpa 构建已清空、Magpie 未运行、无 USB 声卡、无 Gemini Key、CV 无阿拉伯数字/拉丁词源等），已在六份报告和路线衔接中处理，不构成 P0 阻塞。

## 本阶段文档

六份证据报告（对应证据编号 EV-P0-001 至 EV-P0-007，其中 007 为 Genshin 授权语料盘点并归入 03 报告）、风险登记表（RK-01..RK-19）、原始只读证据目录 `evidence/p0/raw/`（含 `collection-manifest.json` 哈希清单），以及本目录 00–06 生命周期记录。整体路线与 P0 范围定义见 [docs/10](../../docs/10-ROADMAP-AND-WBS.md) 与 [开发路线与行动纲要](../../docs/16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md)。
