# P4 ASR Provider — Phase Plan

> 文档版本 0.3.0 ｜ 状态：In Progress ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [目标](#目标) · [三泳道执行计划](#三泳道执行计划) · [任务](#任务) · [交付物](#交付物) · [风险](#风险) · [本阶段文档](#本阶段文档)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P4 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | OpenHands AI（P4 ASR Provider 实施执行者） |
| 关联任务 | P4.1; P4.2; P4.3; P4.4 |
| 关联 ADR | [ADR-008](../../adr/ADR-008-PROCESS-AND-IPC.md)、[ADR-011](../../adr/ADR-011-AUDIO-WORKER-LANGUAGE-AND-CHOTU-BOUNDARY.md)、[ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md)，索引见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-ASR-001, TEST-ASR-002, TEST-ASR-003, TEST-ASR-004, TEST-ASR-005, TEST-ASR-006, TEST-ASR-007, TEST-ASR-008, TEST-ASR-009 |
| 相关 Commit | N/A（进行中） |

## 目标

中文流式识别可替换：ASR 作为独立本地模型服务进程可插拔，契约与 P2 冻结的 `ASRProvider`/`ASRSession` 一致；沙箱只产 E3，目标机产 E4，P4 门禁不被 E3 冒充 E4 提前关闭（沿用 P3 口径）。

## 三泳道执行计划

按 P3 已验证的 A/B/C 分离执行，边界由 [ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md) 的 `IAsrEngine` 接缝与 `DIIS_BUILD_SHERPA_ASR` 开关隔离：

| 泳道 | 范围 | 工单 | 证据等级 | 状态 |
|---|---|---|---|---|
| A. Docker / CI（可移植内核） | ASR 服务骨架与控制面/数据面复用、`IAsrEngine` + `FakeAsrEngine`、ASR 会话层状态机（prime/claim/finalize 3 s/release/reset + epoch/generation 隔离 + 背压）、`src/asr/` TS 客户端与 Registry、评测脚本与语料清单 Schema | P4-T1..T5 | E3 | 未开始 |
| B. 目标机（sherpa 引擎 + E4） | sherpa-onnx 1.13.8 头文件补齐与 ORT/RPATH 固定、`SherpaOnlineEngine` + 48k→16k 重采样、语料落盘与四子集清单、`TEST-ASR-001/002/003/004/009` E4 实测、第二候选同集对比（OQ-12） | P4-T6..T10 | E4 | 未开始 |
| C. 文档与门禁 | ADR-019、`docs/18` ASR Provider 设计、`docs/19` 中文 ASR 测试规范、`docs/11/13` 回填、RK-11/RK-14 更新、四份状态镜像同步、`finalize.py` + `validate.py`、人工签字 | P4-T11 | Documentation Gate | 未开始 |

说明：沙箱（Docker）无目标机语料、模型与 sherpa 库，故泳道 A 只做可移植部分并产出目标机一键运行手册；E4 由项目负责人在目标机执行后回填证据，P4 门禁在此之前保持打开。

## 任务

- [ ] P4-T1 ASR 服务进程骨架 + `IAsrEngine` 接缝 + `FakeAsrEngine` + 复用 P3 控制面帧/memfd 数据面（`native/services/asr/`）
- [ ] P4-T2 ASR 会话层：`prime` 预滚、`claim` 归属、`push` 背压、`finalize` 3 s 超时、`release`/`reset`、epoch 与 generation 隔离 → `TEST-ASR-005/006/007/008` E3 PASS
- [ ] P4-T3 `src/asr/` TS 客户端 + Provider Registry 与 `ProviderCapabilities` 如实填写 + P2 契约测试套件复用
- [ ] P4-T4 评测与证据工具：CER/RTF/首字延迟脚本、语料清单 Schema、`evidence/asr/` 结构与目标机一键运行手册（`scripts/acceptance/`）
- [ ] P4-T5 `docs/18` ASR Provider 设计与 `docs/19` 中文 ASR 测试规范（归一化、CER、首字保留率口径冻结）
- [ ] P4-T6 目标机：sherpa-onnx 1.13.8 官方头文件补齐、固定单一 sherpa+ORT 组合（`$ORIGIN` RPATH、禁 `LD_LIBRARY_PATH` 混链、禁 `/tmp` 存模型）、`DIIS_BUILD_SHERPA_ASR=ON` 构建（RK-14）
- [ ] P4-T7 `SherpaOnlineEngine` 流式推理 + 服务入口 48k/2ch → 16k/单声道下混重采样 + endpoint 与 `finalize` 双轨
- [ ] P4-T8 语料落盘与四子集清单：`zh-base` 200 条（Common Voice clean，≥10 说话人）、`zh-num` 50 与 `zh-mix` 50（LtVox 合成，显式标注 synthetic）、`zh-proper` 50（Genshin 真人专有名词，本地评测不入库）
- [ ] P4-T9 目标机 E4 实测 `TEST-ASR-001/002/003/004/009`，采集 CER、RTF、首字延迟与 PSS
- [ ] P4-T10 第二候选同集对比（Paraformer-zh int8，非流式，流式指标标 N/A）→ OQ-12 选型数据
- [ ] P4-T11 文档与门禁收尾：`03/04/05/06`、`docs/11` 结果状态与 Evidence ID、`docs/13` Evidence Ledger、风险登记表、状态镜像同步、`finalize.py` + `validate.py`、人工签字

## 交付物

- [ ] ASR Adapter（`src/asr/` + `native/services/asr/`）
- [ ] 中文流式识别（sherpa-onnx 流式 Zipformer 基线 `bilingual-zh-en-int8`）
- [ ] Provider Registry（ASR 条目与 capabilities）
- [ ] ASR Test Report（[03-TEST-REPORT.md](03-TEST-REPORT.md) + `evidence/asr/EV-ASR-*.md`）
- [ ] 准确率与延迟报告（CER/RTF/首字延迟，含真人 vs 合成分开报告）
- [ ] [docs/18](../../docs/18-ASR-PROVIDER-DESIGN.md) 与 [docs/19](../../docs/19-CHINESE-ASR-TEST-SPEC.md)

## 风险

- **RK-11 测试集构成**：`zh-num`/`zh-mix` 无真人来源，改用 LtVox 合成（已批准），合成 CER 不得冒充真人 CER；`zh-proper` 用已授权 Genshin 语料，音频不入库、不上云（RK-19）。
- **RK-14 sherpa 构建链**：仅补官方头文件并固定单一 sherpa+ORT 组合；模型与依赖禁放 `/tmp`。
- **RK-12 内存**：ASR 服务 PSS 单独统计（不计入 350 MB），限制 ORT 线程数并记录 Swap 影响。
- **RK-04 许可证**：Zipformer/LtVox 权重仅限本机非商业研究，报告如实标注。
- **诚实证据**：沙箱 E3 不得冒充 E4；`TEST-ASR-001/002/003/004/009` 的正式 PASS 必须来自目标机。

## 本阶段文档

[ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md) ASR 服务进程与数据面契约、[docs/18](../../docs/18-ASR-PROVIDER-DESIGN.md) ASR Provider 设计、[docs/19](../../docs/19-CHINESE-ASR-TEST-SPEC.md) 中文 ASR 测试规范、[03-TEST-REPORT.md](03-TEST-REPORT.md) ASR 测试报告。
