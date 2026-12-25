# P4 ASR Provider — Phase Acceptance

> 文档版本 0.5.0 ｜ 状态：已通过（人工批准，2026-12-26） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [Acceptance Criteria](#acceptance-criteria) · [Exit Criteria](#exit-criteria) · [结论](#结论)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P4 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | OpenHands AI / WorkBuddy AI（P4 ASR Provider 实施执行者，V0–V11） |
| 关联任务 | P4.1; P4.2; P4.3; P4.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md)，含 [ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md) |
| 关联测试 | TEST-ASR-001, TEST-ASR-002, TEST-ASR-003, TEST-ASR-004, TEST-ASR-005, TEST-ASR-006, TEST-ASR-007, TEST-ASR-008, TEST-ASR-009 |
| 相关 Commit | V0–V10 见 [02-IMPLEMENTATION-LOG.md](02-IMPLEMENTATION-LOG.md)；V9 `7b2c8dd`、V10 `cd3ab26`、DEC-P4-015 裁决 `ad84c94`、V11（#53）本切片本地 commit |

## Acceptance Criteria

- [x] TEST-ASR-001..009 PASS；CER 如实记录（[03-TEST-REPORT.md](03-TEST-REPORT.md)、[docs/11](../../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)、`evidence/asr/EV-ASR-*.md`）
  - TEST-ASR-001 **PASS（E4）**：EV-ASR-011，realtime 长句 10/10 ≥1 partial，首字延迟 p50 1694 ms / p95 2013.65 ms；离线全量 346/350，4 条 `zh-base` 低能量/长静音异常已披露
  - TEST-ASR-002 **PASS（E4）**：EV-ASR-012，350/350 终态唯一=1、final=1、error=0、超时 0、串扰 0；四子集 CER 分表如实记录
  - TEST-ASR-003 **PASS（E4）**：EV-ASR-013，realtime 10 ms 帧喂入长句 10/10 首 partial 早于音频结束（相对音频结束 p50 −6399 ms / p95 −4094.45 ms）
  - TEST-ASR-004 **PASS（E4，按 DEC-P4-015 修订口径）**：EV-ASR-014，有/无 prime 30/30 final 文本与 partial 数完全一致、delta=0.000 ≥ 0；模型首字准确率观察值 0.600（观察项、不设通过线）；**原字面口径 0.600<0.950 的 FAIL 事实与根因保留留痕**
  - TEST-ASR-005 **PASS（E3）**：EV-ASR-005，两 utterance 依次 claim，串扰=0
  - TEST-ASR-006 **PASS（E3）**：EV-ASR-006，`--no-final` 注入，finalize 3 s±0.5 s 返回 `TIMEOUT` error，无迟到 final
  - TEST-ASR-007 **PASS（E3）**：EV-ASR-007，release 后零后续事件
  - TEST-ASR-008 **PASS（E3）**：EV-ASR-008，reset 后无残留文本
  - TEST-ASR-009 **PASS（E4）**：EV-ASR-015，`fake`→`sherpa` utterance 边界切换 10/10 终态唯一，丢失=0、重复=0、串扰=0
- [x] 四子集 E4 实测与 CER 分表：`zh-base` 0.21017 / `zh-num` 0.13035 / `zh-mix` 0.33671 / `zh-proper` 0.33937（真人与合成分表，未合并；EV-ASR-011 与 EV-ASR-016..019）
- [x] 第二候选同集对比与 OQ-12 ASR 侧结论（EV-ASR-020，非 TEST ID）：Paraformer-zh int8 非流式同集 CER 与流式指标 `N/A (non-streaming)` 如实标注；流式主链路维持主候选，OQ-12 整体仍 Open 至 P5 补 TTS 侧
- [x] 偏差与决策全部留痕：`DEC-P4-001..017`（[04-DEVIATIONS-AND-DECISIONS.md](04-DEVIATIONS-AND-DECISIONS.md)）

## Exit Criteria

- [x] 上述条件全部有证据（[03-TEST-REPORT.md](03-TEST-REPORT.md)、[docs/11](../../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)、[docs/13](../../docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md)、`evidence/asr/EV-ASR-*.md`）
- [x] [Documentation Gate](../PHASE-GATES.md) 十三项通过（执行者自检如下；门禁已获人工签字放行）

Documentation Gate 十三项自检明细：

| # | 门禁项 | 自检结果 | 依据 |
|---|---|---|---|
| 1 | 交付文件齐全 | 通过（自检） | `native/services/asr/`（`diis-asr-service`、`SherpaOnlineEngine`、`diis-asr-harness`、`diis-asr-offline`、`sherpa/SherpaOnnxPrebuilt.cmake`）、`src/asr/`（客户端与 Registry 注册）、`scripts/acceptance/`（`asr_e4_run.sh`、`asr_e4_report.py`、`asr_e4_tests.py`、`asr_paraformer_compare.py`、`asr_normalize.py`、`asr_metrics.py`、`build_asr_corpus.py`、`sherpa-service-check.sh`）、`evidence/asr/EV-ASR-001/002/005..008/010..020.md`、`evidence/asr/corpus/` 四份清单、`lifecycle/P4/00`–`06` 齐全 |
| 2 | 必填字段无缺失 | 通过（自检） | `lifecycle/P4/00`–`06` 元数据齐全；`05` 人工签字栏已由项目负责人回填 |
| 3 | 接口与代码一致 | 通过（自检） | `src/asr/` 与 P2 冻结契约 `schemas/diis-v0.3.schema.ts`、`schemas/provider-events.schema.json` 零改动（5 个冻结 JSON Schema 与 TS 类型未动）；控制面消息表/状态迁移/capabilities 与实现逐字对齐见 `docs/18`；V7 后公开客户端与 IPC 协议零改动 |
| 4 | Test ID 真实存在 | 通过（自检） | 未新增/未编造 Test ID；`validate.py` `test-references-exist` PASS |
| 5 | 测试状态有证据 | 通过（自检） | 9 条 `TEST-ASR-001..009` 均 PASS 并附真实 Evidence ID 与原始输出；E3（005–008）与 E4（001–004/009）分道标注，`EV-ASR-010`（V7 自测）与 `EV-ASR-020`（V10 选型数据）显式声明非 TEST ID、不计入 PASS |
| 6 | 无未记录的架构变化 | 通过（自检） | 决策 `DEC-P4-001..017` 全记录于 `04`；新增 `ADR-019`（ASR 服务进程与数据面）；构建开关 `DIIS_BUILD_SHERPA_ASR` 默认 OFF，沙箱/CI 零 sherpa 依赖 |
| 7 | 技术资料未过期 | 通过（自检） | `docs/18`/`docs/19` 引擎语义与 E4 数字已最终对齐；`README.md`、`docs/14`、`AGENTS.md`、`docs/10` 状态已同步（见第 11 项）；`docs/16` P04 映射与技术栈行已同步 |
| 8 | 文档链接有效 | 通过（自检） | `validate.py` `markdown-links-fences-headers` PASS；`scripts/finalize.py` 重建 `docs/00-DOCUMENT-INDEX.md` 与 `traceability/DOCUMENT-TRACEABILITY.md` |
| 9 | Roadmap 已更新 | 通过（自检） | `docs/10` P4 验收结果与状态、P5 入口说明已同步；`docs/16` 附录 Issue 映射已更新 |
| 10 | 下阶段 Handoff 完成 | 通过（自检） | `06-NEXT-PHASE-HANDOFF.md` 已填写接口、配置与已知坑（供 P5/P6 使用） |
| 11 | 阶段状态同步 | 通过（自检） | `README.md`、`docs/14`、`AGENTS.md`、`docs/10` 的「当前阶段状态：」行逐字一致；`validate.py` `phase-status-sync` / `no-stale-status-phrases` PASS |
| 12 | 证据台账与证据记录一致 | 通过（自检） | `validate.py` `evidence-ledger-covers-records` / `evidence-references-exist` PASS；`docs/13` 已登记 `EV-ASR-001..020`，停用编号 `EV-ASR-003/004` 仅在废止说明中引用 |
| 13 | 无硬编码用户家目录路径 | 通过（自检） | `validate.py` `no-hardcoded-user-home-paths` PASS；机器可读证据中模型路径统一脱敏为 `<MODEL_DIR>`，`evidence/p0/` 只读历史快照按既有例外保留 |

## 结论

**批准通过（APPROVED）**——项目负责人于 2026-12-26 在门禁对话中明确指示「签字，push」，P4 ASR Provider 门禁放行，本记录据此回填。

生效事项：
1. P4 Documentation Gate 十三项通过，`TEST-ASR-001..009` 全部 PASS（E4 证据 EV-ASR-011..015 + E3 证据 EV-ASR-005..008），`ctest` 9/9、TS 契约与 `npm run check` 全绿、`validate.py` TOTAL_FAIL 0；
2. `TEST-ASR-004` 按 DEC-P4-015 修订口径判 **PASS**（有/无 prime 30/30 final 文本与 partial 数一致、delta=0.000），同时显式保留原字面口径 0.600<0.950 的 FAIL 留痕与根因诊断；模型首字准确率 0.600 作为观察项单报、不设通过线；
3. 四子集 CER 分表如实记录（`zh-base` 0.21017 / `zh-num` 0.13035 / `zh-mix` 0.33671 / `zh-proper` 0.33937），合成语料（`zh-num`/`zh-mix`）与真人语料分表，不合并头条 CER；`EV-ASR-020` 非流式第二候选对比不改变任何 TEST 判定，OQ-12 整体仍 Open 至 P5；
4. 门禁风险继续保持 Open 披露：RK-11（`zh-num`/`zh-mix` 仅合成来源、14M 基线权重未下载未复现）、RK-14（单一 sherpa 1.13.8 + ORT 1.28.2 已固定，但依赖位于本机持久盘 pub-cache，换机需重建）、RK-18（物理 USB Profile U 未覆盖）、RK-19（Genshin 语料仅本机非商业研究评测），以及 ADR-010 全项目非商业研究边界；
5. 签字通过后：四份状态镜像同步为「P0、P1、P2、P3、P4 已通过；P5 可推进（需先出自身规格与独立门禁签字）；P6–P13 未开始」，并按授权 push `p4/asr-provider`（合并至 `main` 另走 PR）。

### 人工签字记录（由项目负责人填写）

| 项目 | 内容 |
|---|---|
| 验收结论 | 批准通过（APPROVED） |
| 签字人 | 项目负责人（chjlxxc，通过 WorkBuddy 门禁对话明确指示「签字，push」，2026-12-26） |
| 签字日期 | 2026-12-26 |
| 附加条件或意见 | ①确认 `TEST-ASR-004` 按 DEC-P4-015 修订口径通过并保留原字面口径 FAIL 留痕；②确认 `EV-ASR-020` 与 OQ-12 ASR 侧结论（整体仍 Open 至 P5）；③确认 RK-11/RK-14/RK-18/RK-19 保持 Open 与 ADR-010 非商业研究边界；④授权 `push origin p4/asr-provider`；合并至 `main` 另走 PR 单独批准 |
