# Phase Gates

> 文档版本 0.4.1 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[Documentation Gate（每阶段）](#documentation-gate每阶段) · [各阶段 Entry / Exit](#各阶段-entry--exit)

## Documentation Gate（每阶段）

- [ ] 交付文件齐全
- [ ] 必填字段无缺失
- [ ] 接口与代码一致
- [ ] Test ID 真实存在
- [ ] 测试状态有证据（`tests/acceptance-test-matrix.md` 状态列为单一 token 且与 `docs/11` 结果状态 leading token 一致；由 `validate.py` `matrix-status-single-token` / `matrix-vs-spec-status` 强制）
- [ ] 无未记录的架构变化
- [ ] 技术资料未过期
- [ ] 文档链接有效
- [ ] Roadmap 已更新
- [ ] 下阶段 Handoff 完成
- [ ] 阶段状态同步（`README.md`、`docs/14`、`AGENTS.md`、`docs/10` 的「当前阶段状态：」行逐字一致，且无过期措辞；见 [docs/15 阶段状态同步](../docs/15-DOCUMENT-LIFECYCLE-MANAGEMENT.md)，由 `validate.py` `phase-status-sync` / `no-stale-status-phrases` 强制）
- [ ] 证据台账与证据记录一致（`docs/13` 台账覆盖全部已提交 `EV-*.md`，正文引用的 Evidence ID 均可解析；由 `validate.py` `evidence-ledger-covers-records` / `evidence-references-exist` 强制）
- [ ] 无硬编码用户家目录路径（代码、配置与机器可读证据不含 `/home/<用户名>`、`/Users/<用户名>` 等绝对路径；见 [ADR-016](../adr/ADR-016-AGENT-GATEWAY-ACP-PROFILES.md) 与 [docs/17](../docs/17-COMPATIBILITY-POLICY.md)，由 `validate.py` `no-hardcoded-user-home-paths` 强制）

> 门禁项以 [docs/15 Documentation Gate](../docs/15-DOCUMENT-LIFECYCLE-MANAGEMENT.md) 为权威清单（当前 13 项）；本表与 `validate.py` 必须保持一致。

## 各阶段 Entry / Exit

| 阶段 | Entry | Exit |
|---|---|---|
| P0 | 依赖：无；输入就绪 | 六份报告齐全且每条结论有证据；仓库 git status 调查前后一致；OQ-01、OQ-02 已回答或标 BLOCKED |
| P1 | 依赖：P0；输入就绪 | 审查记录有签字人；无未裁决的阻塞性 ADR |
| P2 | 依赖：P1；输入就绪 | TEST-CON-001..008 全部 PASS；Mock 支持故障注入 |
| P3 | 依赖：P2；输入就绪 | TEST-AUD-001..006 PASS |
| P4 | 依赖：P3；输入就绪 | TEST-ASR-001..009 PASS；CER 如实记录 |
| P5 | 依赖：P3；输入就绪 | TEST-TTS-001..007 PASS |
| P6 | 依赖：P4, P5；输入就绪 | TEST-BRG-001..010 PASS；五项指标有实测值 |
| P7 | 依赖：P6；输入就绪 | TEST-DLV-001..006 PASS |
| P8 | 依赖：P7；输入就绪 | TEST-CON-006、TEST-CON-009 与端到端级联用例 PASS |
| P9 | 依赖：P8；输入就绪 | TEST-LIVE-001..009 PASS 或如实 BLOCKED |
| P10 | 依赖：P9（P9 若 BLOCKED 须经批准以 Mock 进行并记录偏差）；输入就绪 | TEST-SW-001..008 PASS |
| P11 | 依赖：P10；输入就绪 | TEST-AGT-001..009 与 TEST-SEC-001..004 PASS |
| P12 | 依赖：P11；输入就绪 | TEST-RES-001..007 PASS |
| P13 | 依赖：P12；输入就绪 | 所有发布阻断用例 PASS；需求矩阵无空 Evidence |
