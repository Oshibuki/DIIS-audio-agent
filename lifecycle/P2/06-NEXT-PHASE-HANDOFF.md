# P2 Contract 与 Mock — Next Phase Handoff

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [交接给 P3](#交接给-p3)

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

## 交接给 P3

状态：**交接已生效**——`lifecycle/P2/05-PHASE-ACCEPTANCE.md` 已于 2026-12-25 获项目负责人人工签字批准，P2 本地 commit 与 push 已完成、Issue #3 已关闭，P3 可依据下节开工。

| 项 | 内容 |
|---|---|
| 已完成 | P2.1 `src/core/`（事件信封、EpochFence、IdempotencyGuard、有界队列、11 张状态机表 + Barge-in 规则 = 12 类内核、Delivery/Fallback/Switching/Registry）、`src/ipc/`（UDS 长度前缀 JSON 帧 + `schema_revision=1` 控制握手）、`src/config/`（可移植路径解析器、Agent Profile/主配置校验）；P2.2 `src/testing/mocks/` 五类正式 Mock + 统一 `FaultInjectionConfig`（十类故障注入），`examples/mock-*.ts` 与 `examples/*-example.ts` 改为轻量 re-export；P2.3 `tests/contract/` 24 个 `node:test` 用例 + `tests/fixtures/` FX-SINE/FX-EVT；P2.4 `TEST-CON-001..008` 全部 PASS（EV-CON-004..011）与补充证据 EV-CON-012；阶段状态同步治理规则（docs/15 + validate.py） |
| 未完成与已知问题 | P3 数据面 memfd SPSC ring 与 `SO_PEERCRED` 权限封装属 P3 实现（P2 仅固定控制面帧与握手）；无 USB 声卡，P3 `TEST-AUD-004` 按 ADR-017 Profile V 验收并注明 Profile U NOT COVERED（RK-18 Open）；Magpie 未运行且 `model` 未指定留 P8；RK-12 内存余量、RK-14 sherpa 头文件缺失（P4 入口报批）、RK-16 FlClash TUN 归因仍 Open |
| 下阶段输入 | 冻结契约 `schemas/diis-v0.3.schema.ts` + 5 个 JSON Schema；P2 内核 `src/core/`、`src/ipc/`、`src/config/`（尤其 `src/ipc/framing.ts` 长度前缀帧与 `src/ipc/handshake.ts` 握手）；P0 硬件报告（`evidence/p0/04`）；`docs/03`、`docs/05`、`docs/17`、`adr/ADR-008`/`ADR-011`/`ADR-017`；合成夹具 `tests/fixtures/` |
| 更新清单 | 签字已同步完成：`docs/10` P2→已通过、P3→进行中；`README.md`、`docs/14`、`AGENTS.md` 的「当前阶段状态：」行同步为 P3（见 `docs/15` 阶段状态同步规则）；`docs/16` 附录 P02 状态、Issue #3 关闭；`docs/13` Evidence Ledger 已登记 EV-CON-004..012；`docs/00-DOCUMENT-INDEX.md` 与 `traceability/DOCUMENT-TRACEABILITY.md` 由 `finalize.py` 重建 |

P3 实施硬性提示（源自 P2 实现）：
1. **控制面帧复用**：`src/ipc/framing.ts` 的 `encodeFrame`/`FrameDecoder`（4 字节大端长度前缀 + UTF-8 JSON，上限 1 MiB）与 `src/ipc/handshake.ts` 的 `negotiateHello`（`protocol_version="0.3"`、`schema_revision=1`）已就绪，P3 `audio-worker` 的 UDS 控制面直接复用并对齐 C++ 侧实现；数据面 PCM 走 memfd `SCM_RIGHTS` ring，绝不进入 JSON 帧。
2. **状态机内核复用**：`docs/05` 的 AudioSource、Playback 状态机表已在 `src/core/state-machines.ts` 实现，P3 可直接实例化 `StateMachine` 驱动设备状态转换，避免重复定义。
3. **配置驱动**：`src/config/paths.ts` 为统一路径解析入口，P3 音频节点 selection 须用 PipeWire 稳定 `node.name`，禁写死数字 ID（60/61/73），禁硬编码 `/home/<user>`；`validate.py` 的 `phase-status-sync` 与 `no-stale-status-phrases` 为每阶段门禁必过项。
