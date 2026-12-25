# P0 项目基线与只读调查 — Input And Dependencies

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [输入](#输入) · [依赖](#依赖) · [Entry Criteria](#entry-criteria) · [审查结果](#审查结果)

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
| 关联 ADR | ADR-010 至 ADR-016（见 [ADR 索引](../../adr/ADR-INDEX.md)） |
| 关联测试 | 文档审查（无独立 Test ID） |
| 相关 Commit | 基线 `35f6afa`（未 push）；P0 交付物已于签字后本地提交（不 push） |

## 输入

本文档包（`docs/01`–`docs/16`、`prompts/PHASE-0-READONLY-AUDIT.md`、ADR-001 至 ADR-016）；目标机器与仓库的只读访问（Chotu kit `/home/chjlxxc/CodeBuddy/chotu-cn-coding-agent-kit`、LtVox 上游源码目录、本机音频服务与模型目录）。

实际核对版本：DIIS 基线 commit `35f6afa`；Chotu kit HEAD `2d7fea6f17cea0f7115cec0714791ccdc40b7313`（分支 `feature/g7-g8-g9`）；LtVox 上游 HEAD `811d669b07eebcf96c9ad2b72fa022823eeef1c5`。完整记录见 [06-PROJECT-BASELINE.md](../../evidence/p0/06-PROJECT-BASELINE.md)。

## 依赖

前置阶段依赖：无（P0 为首阶段）。外部工具依赖：`git`、`gh`（已登录 `Oshibuki`）、PipeWire 用户会话工具（`wpctl`、`pw-dump`、`pactl`）、`lscpu`/`lsusb`/`lspci`/`glxinfo`、`g++`/`cmake`/`pkg-config`、Python 3 与 Node 22（仅用于文档脚本与版本核查）。

## Entry Criteria

- [x] 前置阶段验收记录为通过（P0 无前置）
- [x] 输入可访问且版本已记录
- [x] 所需授权（下载、上传、sudo、系统配置）已获书面批准或确认不需要（经用户在 Q21 最终确认授权：P0 只读调查，**不下载、不上传、不 sudo、不改系统配置、不录音、不修改外部仓库**；DIIS 内报告写入范围见 `04` 偏差记录）

## 审查结果

PASS（入口条件满足）。P0 于 2026-12-25 在用户回复「确认，开始执行」后启动；启动前已完成基线本地 commit `35f6afa` 与 GitHub Issues #1–#14 建立，基线时 DIIS 工作区干净。P0 执行结果见 [02-IMPLEMENTATION-LOG.md](02-IMPLEMENTATION-LOG.md)。
