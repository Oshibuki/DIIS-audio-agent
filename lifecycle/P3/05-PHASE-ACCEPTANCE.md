# P3 Linux Audio POC — Phase Acceptance

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [Acceptance Criteria](#acceptance-criteria) · [Exit Criteria](#exit-criteria) · [结论](#结论)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P3 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P3 Linux Audio POC 实施执行者） |
| 关联任务 | P3.1; P3.2; P3.3; P3.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md)，含 [ADR-018](../../adr/ADR-018-PIPEWIRE-BACKEND-BINDING-AND-HOTPLUG-DESIGN.md) |
| 关联测试 | TEST-AUD-001, TEST-AUD-002, TEST-AUD-003, TEST-AUD-004, TEST-AUD-005, TEST-AUD-006 |
| 相关 Commit | P2 签字 commit `abf98f5`；T1–T7 本地 commit `1c22043`..`e9e2c1d`（未 push）；T8a/T8b/T9/T10 随本次签字本地 commit（不 push） |

## Acceptance Criteria

- [x] TEST-AUD-001..006 PASS（[03-TEST-REPORT.md](03-TEST-REPORT.md)、[docs/11](../../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)）
  - TEST-AUD-001 PASS（E4）：EV-AUD-001，连续采集 1805 s / 180503 帧，未标记缺口=0、xrun=0（如实记录）
  - TEST-AUD-002 PASS（E4）：EV-AUD-002，Sample Cursor 单调连续，违例=0
  - TEST-AUD-003 PASS（E3）：EV-AUD-003，3 s 阻塞缺口标记
  - TEST-AUD-004 **PASS (Profile V per ADR-017)**：EV-AUD-004，10/10 恢复、单次最大 0.0223 s ≤5 s、旧代接受 0、崩溃 0、默认路由还原、残留 0；**Profile U physical USB: NOT COVERED (no hardware)**（RK-18 Open）
  - TEST-AUD-005 PASS（E3 + E4 本机 Profile V）：EV-AUD-005，generation 1→11 递增、旧代接受 0
  - TEST-AUD-006 PASS（E3）：EV-AUD-006，容量 512 有界、PSS 增量 4164 KB ≤ 5 MB

## Exit Criteria

- [x] 上述条件全部有证据（[03-TEST-REPORT.md](03-TEST-REPORT.md)、[docs/11](../../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)、[docs/13](../../docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md)、`evidence/audio/EV-AUD-001..006.md`）
- [x] [Documentation Gate](../PHASE-GATES.md) 十一项通过（执行者自检如下；门禁最终放行以人工签字为准）

Documentation Gate 十一项自检明细：

| # | 门禁项 | 自检结果 | 依据 |
|---|---|---|---|
| 1 | 交付文件齐全 | 通过（自检） | `native/audio-worker/core/pipewire_device_backend.*`、`cli/pipewire_capture_cli.cpp`、`scripts/acceptance/*`、`evidence/audio/hotplug-evidence.schema.json`、EV-AUD-001..006 齐全 |
| 2 | 必填字段无缺失 | 通过（自检） | `lifecycle/P3/00`–`06` 元数据齐全；签字栏已回填 |
| 3 | 接口与代码一致 | 通过（自检） | `IDeviceBackend` 签名未改；`DIIS_BUILD_PIPEWIRE_BACKEND=ON` 构建通过；ctest 7/7、Node 10/10；P1 冻结 `schemas/*.json` 零改动 |
| 4 | Test ID 真实存在 | 通过（自检） | 未新增 Test ID；`validate.py` `test-references-exist` PASS |
| 5 | 测试状态有证据 | 通过（自检） | 6 条均 PASS 并附真实 Evidence ID 与原始输出；E3≠E4 分道，Profile V 标注口径合规 |
| 6 | 无未记录的架构变化 | 通过（自检） | 决策 DEC-P3-001..006 全记录于 `04`，新增 ADR-018 |
| 7 | 技术资料未过期 | 通过（自检） | README、`docs/14`、`AGENTS.md`、`docs/10` 状态已同步（见第 11 项） |
| 8 | 文档链接有效 | 通过（自检） | `validate.py` `markdown-links-fences-headers` PASS |
| 9 | Roadmap 已更新 | 通过（自检） | `docs/10` P3→已通过、P4/P5→可并行推进 |
| 10 | 下阶段 Handoff 完成 | 通过（自检） | `06-NEXT-PHASE-HANDOFF.md` 已填写，随签字生效 |
| 11 | 阶段状态同步 | 通过（自检） | `README.md`、`docs/14`、`AGENTS.md`、`docs/10` 的「当前阶段状态：」行逐字一致；`validate.py` `phase-status-sync` / `no-stale-status-phrases` PASS |

## 结论

**批准通过（APPROVED）**——项目负责人于 2026-12-25 在门禁确认中明确授权「签字放行并同步状态镜像」，P3 Linux Audio POC 门禁放行，本记录据此回填。

生效事项：
1. P3 Documentation Gate 十一项通过，`TEST-AUD-001..006` 全部 PASS（E4 本机证据 EV-AUD-001/002/004/005 + E3 证据 EV-AUD-003/006），`ctest` 7/7、Node 单测 10/10、`validate.py` TOTAL_FAIL 0，允许进入 P4 ASR Provider 与 P5 TTS Provider（按 ADR-012 可并行推进）；
2. `TEST-AUD-004` 按 ADR-017 Profile V 判定 **PASS (Profile V per ADR-017)**，同时显式声明 **Profile U physical USB: NOT COVERED (no hardware)**；风险 RK-18 保持 Open（物理 USB 热插拔未实测 + P6 耳机低回声增量硬件未确认），P13 Release Notes 与 Known Issues 须显著披露；
3. P1 冻结契约（5 个 `schemas/*.json` 与 `schemas/diis-v0.3.schema.ts`）零改动，热插拔证据 Schema 独立置于 `evidence/audio/hotplug-evidence.schema.json`，ADR-018 Accepted、DEC-P3-006 确认；
4. 按授权完成 P3 本地 git commit 并 **不 push**（沿用 T4–T7 惯例），四份状态镜像同步为「P0、P1、P2、P3 已通过；P4、P5 可并行推进；P6–P13 未开始」。

### 人工签字记录（由项目负责人填写）

| 项目 | 内容 |
|---|---|
| 验收结论 | 批准通过（APPROVED） |
| 签字人 | 项目负责人（chjlxxc，通过 WorkBuddy 门禁对话明确授权「签字放行并同步状态镜像」，2026-12-25） |
| 签字日期 | 2026-12-25 |
| 附加条件或意见 | ①确认 `04` 中 DEC-P3-006 与 ADR-018；②确认 `TEST-AUD-004` 按 ADR-017 Profile V 通过并保持 `Profile U physical USB: NOT COVERED` 与 RK-18 Open；③授权完成 P3 本地 commit（不 push）并同步四份状态镜像；④P4/P5 可并行推进，P4 入口 sherpa 头文件报批、P6 WebRTC APM dev、P8 Magpie 启动与 `model` 手动指定、P11 `claude-agent-acp` 安装仍按各阶段入口报批；⑤30 分钟采集 xrun=0 如实记录，无美化 |
