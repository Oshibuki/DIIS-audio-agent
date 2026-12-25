# P1 架构和接口冻结 — Deviations And Decisions

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [偏差与决策](#偏差与决策)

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

## 偏差与决策

本阶段未违反任何已批准的验收判据。下表登记 P1 审查过程中的裁决记录（DEC）与包装/边界决策；DEC-P1-001..004、DEV-P1-001..002 已随 2026-12-25 P1 门禁人工签字一并获项目负责人确认，ADR-017 判据与 `docs/17` 规范自该签字起正式生效。

| ID | 偏差 | 原因 | ADR | 批准人 |
|---|---|---|---|---|
| DEC-P1-001 | ADR-007 维持 Proposed 至 P9 入口终裁；ADR-004 的 AEC 具体选型维持 Proposed 至 P6 POC 终裁（两者接口规则冻结） | 两者均属路线图已排定的后续阶段决策点；P1/P2 契约只依赖已冻结的 `RealtimeSpeechProvider` 独立接口与 `AECProvider` 边界，不依赖传输/算法选型终裁，故裁决为非 P1 阻塞性延期项 | ADR-007、ADR-004 | 审查执行者裁决（随 P1 门禁报项目负责人确认） |
| DEC-P1-002 | ADR-011 决策条文按 P0 证据细化为「DIIS 自有桥接 TU（`native/services/tts-ltvox/`）+ 仅编译 Apache-2.0 LtVox 上游源码」，不复制/链接 kit 内无 LICENSE 的 `ltvox_tts.cpp`/`g6_bridge.cpp` | P0 发现 kit 根目录无 LICENSE、`g6_bridge.cpp` 硬编码用户绝对路径且忽略 `request_id`/共享全局 arena；该细化是落实 ADR-011 版权隔离与可移植性本意的实现边界澄清，不改变其进程隔离与语言选型结论 | ADR-011 | 审查执行者裁决（随 P1 门禁报项目负责人确认） |
| DEC-P1-003 | ADR-017 由 P0 入档时的 Proposed 转为 Accepted（自 P1 门禁人工签字起正式生效）；`TEST-AUD-004` 保持 `PLANNED`、RK-18 保持 Open | 用户无 USB 声卡，P0 门禁已批准 Profile U/Profile V 分离路线；P1 审查确认 `hotplug_profile` 放测试 Evidence 元数据、不改公开 `AudioSource` TS 字段 | ADR-017、ADR-010 | ADR-017 路线批准人：项目负责人（2026-12-25 P0 门禁明确选项批准）；判据生效待 P1 签字 |
| DEC-P1-004 | 配置文件 Schema 与 Agent Profile Schema 采用 `src/config/` TS 校验实现（P2 落地），**不新增 `schemas/*.json` 文件** | `scripts/validate.py` 硬编码断言 `schemas/*.json` 数量恰为 5（`schema-meta-validation`）；保持 5 个跨进程线协议 JSON Schema 职责单一，配置/Profile 属进程内校验 | ADR-014、ADR-016（关联 `docs/17`） | 审查执行者裁决（工具链硬约束） |
| DEV-P1-001 | Compatibility Policy 与 P1.3 仓库布局/路径/Agent Profile 配置规范合并由单一文档 `docs/17-COMPATIBILITY-POLICY.md` 承载；骨架目录仅放 `.gitkeep` 而不放普通 `README.md` | 保持文档索引内聚、避免目录规范散落两处；`validate.py` 要求全仓非豁免 Markdown 均含 `> 文档版本` 版本头与 `**目录**`，骨架代码目录放普通 README 会产生噪音文档 | N/A（不改变架构决策，仅交付物文件组织） | 审查执行者说明（随 P1 门禁报项目负责人确认） |
| DEV-P1-002 | 公开 `AudioSource` TS 类型**不**新增 `hotplug_profile` 字段，仅将 `hotplug_profile`（`"U_physical_usb"`/`"V_virtual_pipewire"`）写入 audio-worker 测试日志与 Evidence 元数据 | `generation` 与 `discontinuity` 已能承载运行时重连语义；测试口径标签属测试观测元数据而非业务音频源属性，避免为测试 Profile 污染公开接口 Schema | ADR-017、ADR-003 | 审查执行者裁决（随 P1 门禁报项目负责人确认） |

