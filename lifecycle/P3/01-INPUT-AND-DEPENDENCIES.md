# P3 Linux Audio POC — Input And Dependencies

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [输入](#输入) · [依赖](#依赖) · [Entry Criteria](#entry-criteria) · [审查结果](#审查结果)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P3 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P3 Linux Audio POC 实施执行者） |
| 关联任务 | P3.1; P3.2; P3.3; P3.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md)，含 [ADR-017](../../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md)、[ADR-018](../../adr/ADR-018-PIPEWIRE-BACKEND-BINDING-AND-HOTPLUG-DESIGN.md) |
| 关联测试 | TEST-AUD-001, TEST-AUD-002, TEST-AUD-003, TEST-AUD-004, TEST-AUD-005, TEST-AUD-006 |
| 相关 Commit | T1–T7 `1c22043`..`e9e2c1d`；T8a/T8b/T9/T10 `32869a2`（本地，不 push） |

## 输入

- P0 硬件与音频栈报告（`evidence/p0/01-ENVIRONMENT-REPORT.md`、`04-HARDWARE-CAPABILITY-REPORT.md`、`03-DEPENDENCY-AND-LICENSE-REPORT.md`）：Deepin 25、PipeWire 1.6.4、`libpipewire-0.3` 1.6.4 开发头齐备、内置 HDA SN6140 Analog（Sink 60/Source 61）、无物理 USB 声卡。
- P2 冻结契约（`schemas/diis-v0.3.schema.ts` + 5 个 JSON Schema）与 P2 内核 `src/core/`、`src/ipc/`、`src/config/`。
- [ADR-017](../../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md)（Profile V 替代口径）、[docs/11](../../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)、[docs/16](../../docs/16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md) P3 行动纲要。

## 依赖

- 前置阶段：P2（已通过，签字 commit `abf98f5`）。
- 目标机构建依赖：`cmake 3.31.4`、`ninja 1.12.1`、`pkg-config` + `libpipewire-0.3` 1.6.4、`wpctl`/`pw-cli`/`pactl`/`pw-loopback`；均已在本机就绪，无需安装即可执行验收脚本（脚本在 CLI 缺失时给出构建命令并退出，不自动安装依赖）。

## Entry Criteria

- [x] 前置阶段验收记录为通过（P2 已通过）
- [x] 输入可访问且版本已记录（P0/P2 报告与冻结契约齐全）
- [x] 所需授权已获确认：Profile V 虚拟节点测试仅操作自建 `diis-aud004-vsink`，严禁重启/卸载系统服务、严禁触碰物理 Sink 60/Source 61、RNNoise 与他人 `null-sink`；路由快照与 trap 还原（[profile-v-hotplug.sh](../../scripts/acceptance/profile-v-hotplug.sh)）

## 审查结果

Entry Criteria 全部满足；P3 已通过人工签字放行（见 [05-PHASE-ACCEPTANCE.md](05-PHASE-ACCEPTANCE.md)）。无 USB 声卡按 ADR-017 Profile V 验收，Profile U 物理 USB 覆盖缺口以 RK-18 Open 保留披露。
