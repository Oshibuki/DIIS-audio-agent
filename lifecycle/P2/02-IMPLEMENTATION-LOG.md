# P2 Contract 与 Mock — Implementation Log

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [记录](#记录)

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

## 记录

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-25 | 治理规则 | `docs/15`、`lifecycle/PHASE-GATES.md`、`docs/16`、`README.md`、`docs/14`、`AGENTS.md`、`docs/10`、`scripts/validate.py` | 设立「阶段状态同步」规则（每阶段门禁通过须同步状态镜像文件并清过期措辞），纳入 `phase-status-sync` / `no-stale-status-phrases` 强制校验；顺带修正 README/docs/14 过期状态 | 防止入口文档过期误导后续 Coding Agent；Documentation Gate 增至 11 项 | 已签字通过 |
| 2026-12-25 | P2.1 契约内核 | `src/core/`（envelope、queue、state-machine、state-machines、barge-in、delivery-ledger、fallback、switching、registry、index） | 实现事件信封构造/校验、EpochFence、IdempotencyGuard、有界队列、11 张状态机表+Barge-in 规则、Delivery/Fallback/Switching/Registry 内核 | 正式产品业务代码自 P2 起落地；`examples/*-example.ts` 改为 re-export | 已签字通过 |
| 2026-12-25 | P2.1 IPC 与配置 | `src/ipc/`（framing、handshake）、`src/config/`（paths、profile） | UDS 长度前缀 JSON 帧、`schema_revision=1` 控制握手、统一可移植路径解析器与 Agent Profile/主配置校验 | 不改冻结的 5 个 JSON Schema；`schema_revision` 落内部握手消息 | 已签字通过 |
| 2026-12-25 | P2.2 五类 Mock | `src/testing/mocks/`（faults、support、mock-asr/tts/llm/realtime/agent）；`examples/mock-*.ts`、`examples/_support.ts` | 实现统一 `FaultInjectionConfig` 与五类正式 Mock；`examples/` 改为轻量 re-export | 兼容 `validate.py` 与 SMOKE 10/10；Realtime Mock 不 import ASR/TTS | 已签字通过 |
| 2026-12-25 | P2.3 契约测试与夹具 | `tests/contract/*.test.ts`（10 文件）、`tests/fixtures/fx-sine.json`、`fx-evt.json` | 建立共用契约套件覆盖 TEST-CON-001..008、故障注入、路径解析与 IPC 单测；合成夹具可入库 | 24/24 PASS（E3） | 已签字通过 |
| 2026-12-25 | P2.4 证据与验收 | `evidence/contracts/EV-CON-004..012.md`、`docs/11`、`tests/acceptance-test-matrix.md`、`docs/13`、`lifecycle/P2/00–06` | 逐条登记 TEST-CON-001..008 证据，填写 Documentation Gate 自检 | TOTAL_FAIL 0 | 已签字通过 |
