# P1 架构和接口冻结 — Phase Plan

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [目标](#目标) · [任务](#任务) · [交付物](#交付物) · [风险](#风险) · [本阶段文档](#本阶段文档)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P1 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P1 架构与接口冻结审查执行者） |
| 关联任务 | P1.1; P1.2; P1.3; P1.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md)（ADR-001 至 ADR-017） |
| 关联测试 | 文档审查（无独立 Test ID） |
| 相关 Commit | P0 基线 commit `b912777733925f2fdb79efba9336374b984f96d3`；P1 签字后本地完成 commit（hash 记录于 Issue #2 关闭评论，已 push 至 origin/main） |
| 阶段状态 | 已通过（人工批准，2026-12-25） |

## 目标

完成架构审查并冻结 0.3

## 任务

- [x] 审查 PRD、架构、接口、状态机、事件协议（P1.1：同步 P0 实测事实，修正 `provider_id`/`provider_instance_id` 位于 `payload` 的文档描述；确认 TS 类型与 5 个 JSON Schema 零改动即可冻结）
- [x] 裁决所有 Proposed ADR（P1.2：ADR-001..006、008..016 全部 Accepted；ADR-004 规则 Accepted、AEC 具体选型非阻塞延期 P6 终裁；ADR-007 显式延期 P9 入口终裁；ADR-017 采纳 Accepted 自 P1 门禁签字生效；阻塞性未裁决 ADR = 0）
- [x] 确定语言与仓库布局（P1.3：TS ESM Node.js ≥22.12 + C++20 CMake ≥3.22；19 个目录骨架与 `.gitkeep`；`native/CMakeLists.txt` 与 `tsconfig.json`/`package.json` 冻结配置）
- [x] 制定兼容性策略（P1.4：`docs/17` 规定协议版本、`schema_revision`、Provider 能力三态、隐私上云分层、跨用户可移植路径规范与 Agent Profile 配置结构）

## 交付物

- [x] PRD（[docs/01](../../docs/01-PRODUCT-REQUIREMENTS.md)，P1 复核更新）
- [x] System Architecture（[docs/04](../../docs/04-SYSTEM-ARCHITECTURE.md)，P1 复核更新）
- [x] DIIS 0.3 Interface（[docs/03](../../docs/03-DIIS-0.3-INTERFACE-SPECIFICATION.md)，P1 复核更新）
- [x] State Machines（[docs/05](../../docs/05-STATE-MACHINES.md)，P1 复核更新）
- [x] Event Protocol（见 [docs/03](../../docs/03-DIIS-0.3-INTERFACE-SPECIFICATION.md) 事件信封/事件目录与 `schemas/*.schema.json`，P1 零破坏冻结）
- [x] ADR（[adr/ADR-INDEX.md](../../adr/ADR-INDEX.md)，ADR-001 至 ADR-017）
- [x] Compatibility Policy（[docs/17-COMPATIBILITY-POLICY.md](../../docs/17-COMPATIBILITY-POLICY.md)，新建权威文本）

## 风险

原计划风险「假设被 P0 推翻」已排查闭环：P0 实测事实（kit 非流式 ASR 接口与 TTS 全局指针/arena 非重入、kit 无 LICENSE、ORT 多版本冲突、USB 声卡缺席、内存可见 12.45 GiB）均已回写 PRD/架构/状态机/接口文档与 ADR，未推翻 0.3 顶层契约。

P1 遗留风险（均不阻塞 P1 文档冻结，已登记跟踪）：
- RK-18（Open）：用户无 USB 声卡，`TEST-AUD-004` 物理 Profile U 覆盖缺口保留，按 ADR-017 Profile V 在 P3 实测并在 P13 Known Issues 披露。
- RK-14（Open）：本机缺 sherpa C/C++ 头文件与持久盘构建环境，P4 入口须报批补齐（禁止放 `/tmp`）。
- RK-12 / RK-13（Open）：内存余量紧张与 LtVox 非重入已由进程隔离与 P1 准入水位约束缓解，实测验收分别在 P5/P12。
- ADR-017 判据生效以 P1 门禁人工签字为前提；P1 未签字前不做 P1 commit、不关 Issue #2。

## 本阶段文档

- 核心交付物：[docs/01](../../docs/01-PRODUCT-REQUIREMENTS.md)、[docs/03](../../docs/03-DIIS-0.3-INTERFACE-SPECIFICATION.md)、[docs/04](../../docs/04-SYSTEM-ARCHITECTURE.md)、[docs/05](../../docs/05-STATE-MACHINES.md)、[docs/17](../../docs/17-COMPATIBILITY-POLICY.md)、[ADR 索引](../../adr/ADR-INDEX.md)。
- 同步复核文档：`docs/02`、`docs/06`、`docs/07`、`docs/09`、`docs/12`、`docs/10`、`docs/13`。
- 构建与布局配置：`package.json`、`tsconfig.json`、`.gitignore`、`native/CMakeLists.txt` 及 `src/`、`native/`、`tests/contract`、`tests/fixtures` 骨架目录（仅 `.gitkeep` 占位，无产品业务代码）。
- 本阶段治理记录：`lifecycle/P1/00`–`06`、证据记录 [EV-CON-003](../../evidence/contracts/EV-CON-003.md)。

