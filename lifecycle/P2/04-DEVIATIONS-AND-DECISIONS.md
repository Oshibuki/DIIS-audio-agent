# P2 Contract 与 Mock — Deviations And Decisions

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [偏差与决策](#偏差与决策)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P2 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P2 Contract 与 Mock 实施执行者） |
| 关联任务 | P2.1; P2.2; P2.3; P2.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-CON-001, TEST-CON-002, TEST-CON-003, TEST-CON-004, TEST-CON-005, TEST-CON-006, TEST-CON-007, TEST-CON-008 |
| 相关 Commit | P1 签字 commit `abf98f5`；P2 签字后本地完成 commit（hash 记录于 Issue #3 关闭评论，已 push 至 origin/main） |

## 偏差与决策

以下为 P2 开工前经用户逐项确认的决策（2026-12-25），均不改变冻结契约与架构不变量；无未批准偏差。

| ID | 决策 | 原因 | ADR | 批准人 |
|---|---|---|---|---|
| DEC-P2-001 | P2 门禁以 `TEST-CON-001..008` 为准，修正 `tests/contract-test-plan.md` 与 `lifecycle/P1/06` 的 `001..009` 笔误；`TEST-CON-009` 明确属 P8 | `docs/10`、`PHASE-GATES`、`prompts/PHASE-2`、`lifecycle/P2/00–06` 一致写 `001..008`；009 依赖级联与 Delivery Ledger，P2 无法验收 | 无（文档笔误修正） | 项目负责人（2026-12-25 全部同意推荐） |
| DEC-P2-002 | 实现表驱动通用状态机内核，登记 `docs/05` 11 张状态机表 + Barge-in 强制规则 = 12 类内核；`TEST-CON-006`「100%」解释为每张已登记表的合法/非法转换用例覆盖 100%；`examples/*-example.ts` 与 `mock-*.ts` 统一轻量 re-export | 满足 `docs/17:67`「12 类内核」与 TEST-CON-006，避免与 P6–P11 业务语义重叠；单一实现源 | 无 | 项目负责人 |
| DEC-P2-003 | `schema_revision=1` 落 `src/ipc/handshake.ts` 内部 UDS 控制握手消息，不改冻结的 TS 类型与 5 个 JSON Schema | `docs/17:23` 明确在 initialize/hello 控制消息携带；控制握手非事件信封，不触发 `len(S)==5` 红线 | 无 | 项目负责人 |
| DEC-P2-004 | 定义统一 `FaultInjectionConfig`（延迟/超时/丢帧/崩溃/部分结果/迟到旧 epoch/重复幂等键/慢消费者/连接失败），五类 Mock 共用；`MockRealtimeProvider` 第二参数兼容布尔 `failConnect` | 兑现 `tests/contract-test-plan.md`「同一套件用于所有 Provider」，供 P4–P11 复用；兼容 SMOKE 10/10 | 无 | 项目负责人 |
| DEC-P2-005 | 设立「阶段状态同步」规则：每阶段门禁通过须在同一提交内同步 `README.md`、`docs/14`、`AGENTS.md`、`docs/10` 的「当前阶段状态：」规范行并清过期措辞，纳入 `validate.py` `phase-status-sync` / `no-stale-status-phrases` 强制；同步修正现有 README/docs/14 过期状态；Documentation Gate 增至 11 项 | 防止入口文档过期误导后续 Coding Agent（用户 2026-12-25 明确要求立规） | 无（治理规则，见 `docs/15`） | 项目负责人 |
| DEC-P2-006 | 契约测试用 `.test.ts` + `node:test`（不扩展 `tsconfig.json` 冻结 `include`）；Evidence 沿用 `EV-CON-004..011` 逐条对应 `TEST-CON-001..008`，补充 `EV-CON-012` | 兑现 `lifecycle/P1/06:35`「逐条对应真实测试与 Evidence」且不动冻结配置 | 无 | 项目负责人 |
| DEC-P2-007 | P2 在 `src/ipc/` 固定 UDS 控制面帧与握手常量；memfd ring 与 `SO_PEERCRED` 实测留 P3 | 控制面帧格式是 P2 编解码的天然产物，提前固定避免 P3 返工；数据面依赖真实设备 | 无 | 项目负责人 |
