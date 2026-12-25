# P4 ASR Provider — Phase Plan

> 文档版本 0.6.2 ｜ 状态：已通过（人工批准，2026-12-26） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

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
| 相关 Commit | 0f837cc（V0）、ab839a5（V4）、4e09fb3（V6）、d7a35d9/70df081/70b0583（V1）、d383b16..0d9b7cf（V2）、e415057/2e21cff（V3）、0709c08（文档同步）、V5 文档对齐（#49）、b27d6e6/00b4d1e（V7）、6b07641（V8）、7b2c8dd（V9）、cd3ab26（V10）、ad84c94（DEC-P4-015 裁决）、V11（#53，本切片本地 commit） |

## 目标

中文流式识别可替换：ASR 作为独立本地模型服务进程可插拔，契约与 P2 冻结的 `ASRProvider`/`ASRSession` 一致；沙箱只产 E3，目标机产 E4，P4 门禁不被 E3 冒充 E4 提前关闭（沿用 P3 口径）。

## 三泳道执行计划

按 P3 已验证的 A/B/C 分离执行，边界由 [ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md) 的 `IAsrEngine` 接缝与 `DIIS_BUILD_SHERPA_ASR` 开关隔离：

| 泳道 | 范围 | 工单 | 证据等级 | 状态 |
|---|---|---|---|---|
| A. Docker / CI（可移植内核） | 帧环预重构（V0）、最小端到端链路 + 构建开关 + 重采样（V1）、会话生命周期（V2）、异常路径（V3）、评测与证据工具链（V4）、文档对齐（V5） | V0–V5（#42、#45、#46、#47、#43、#49） | E3 | 完成：V0–V5 已完成，V5 已对齐控制面/状态/能力与脚本口径 |
| B. 目标机（sherpa 引擎 + E4） | sherpa 构建自检（V6）、真引擎接入与 endpoint 双轨（V7）、四子集语料（V8）、E4 实测（V9）、第二候选对比（V10） | V6–V10（#44、#48、#50、#51、#52） | E4 | 完成：V6、V7、V8、V9、V10 已完成（EV-ASR-002、EV-ASR-010、EV-ASR-011..019、EV-ASR-020 与 corpus 清单）；V9 `TEST-ASR-004` 按 DEC-P4-015 修订口径判 PASS（原字面口径 FAIL 留痕）；V10 已产 OQ-12 ASR 选型数据（DEC-P4-016/017） |
| C. 文档与门禁 | `docs/11/13` 回填、RK-11/RK-14 更新、四份状态镜像同步、文档最终对齐、`finalize.py` + `validate.py`、人工签字 | V11（#53） | Documentation Gate | 完成并已签字（2026-12-26 人工批准通过；`05` 自检十三项与签字记录已回填） |

说明：沙箱（Docker）无目标机语料、模型与 sherpa 库，故泳道 A 只做可移植部分并产出目标机一键运行手册；E4 由项目负责人在目标机执行后回填证据，P4 门禁在此之前保持打开。

## 任务

按纵向切片（tracer bullet）执行，规格见 GitHub Issue #41，切片与阻塞关系见 #42–#53：

- [x] V0 预重构：音频帧环与帧头提取为共享模块，audio-worker 保持全绿（#42，零阻塞）
- [x] V4 评测与证据工具链：归一化/CER/首字延迟/首字不劣化/RTF、清单 Schema、证据目录、设备手册骨架（#43，零阻塞）
- [x] V6 目标机 sherpa 构建与独立推理自检，前置证伪 RK-14（#44，零阻塞）
- [x] V1 最小端到端识别链路（假引擎）+ 模型服务构建开关 + 48k→16k 重采样 + TS 客户端与 Registry + 契约套件（#45，依赖 V0）
- [x] V2 会话边界与生命周期：prime 预滚、claim 归属、release/reset/close 幂等、epoch/generation 隔离、背压与不连续 → `TEST-ASR-005/007/008` E3 PASS（#46，依赖 V1）
- [x] V3 异常路径：finalize 3 s 超时与引擎崩溃恢复 → `TEST-ASR-006` E3 PASS（#47，依赖 V2）
- [x] V7 真引擎接入与 endpoint 双轨（目标机，#48；E4 自测证据 [EV-ASR-010](../../evidence/asr/EV-ASR-010.md)，不产 CER，`TEST-ASR-001..004/009` 仍待 V9）
- [x] V5 文档与沙箱实现对齐（V1–V4 范围）：控制面消息表/字段/状态迁移/capabilities 与实现逐字对齐，归一化与指标脚本映射，决策记录更新（#49，依赖 V1、V2、V3、V4）
- [x] V8 四子集语料落盘与可复现清单；`zh-num`/`zh-mix` 用 LtVox 上游二进制合成，绕开 P5（#50，依赖 V4；清单见 `evidence/asr/corpus/`，DEC-P4-014）
- [x] V9 目标机 E4 实测 `TEST-ASR-001/002/003/004/009` + CER/RTF/首字延迟（#51，依赖 V7、V8；证据 `EV-ASR-011..015` 汇总 / `016..019` 子集运行；001/002/003/004/009 PASS，004 按 DEC-P4-015 修订口径判 PASS，原字面口径 FAIL 留痕）
- [x] V10 第二候选同集对比（Paraformer-zh int8，非流式）→ OQ-12（#52，依赖 V8、V9；证据 [EV-ASR-020](../../evidence/asr/EV-ASR-020.md)，OQ-12 给出 ASR 可裁决结论：流式主链路维持主候选，Paraformer 记为离线/整段候选；DEC-P4-016/017）
- [x] V11 阶段门禁收尾与文档最终对齐（#53，依赖 V5、V9、V10；`05` 十三项自检与签字记录、`06` 交接已写入，`tests/acceptance-test-matrix.md` P3/P4 已回填，RK-11/RK-14 已更新；**2026-12-26 获项目负责人人工签字通过**）

泳道 A 已完成 V0–V5，目标机侧 V6–V10 已完成（V9 的 `TEST-ASR-004` 已按 DEC-P4-015 修订口径判 PASS）；V11（阶段门禁收尾与文档最终对齐）已完成并获项目负责人人工签字通过（2026-12-26），P4 门禁放行。

## 交付物

- [x] ASR Adapter（`src/asr/` + `native/services/asr/`）
- [x] 中文流式识别（sherpa-onnx 流式 Zipformer 基线 `bilingual-zh-en-int8`）
- [x] Provider Registry（ASR 条目与 capabilities）
- [x] ASR Test Report（[03-TEST-REPORT.md](03-TEST-REPORT.md) + `evidence/asr/EV-ASR-*.md`）
- [x] 准确率与延迟报告（CER/RTF/首字延迟，含真人 vs 合成分开报告）
- [x] [docs/18](../../docs/18-ASR-PROVIDER-DESIGN.md) 与 [docs/19](../../docs/19-CHINESE-ASR-TEST-SPEC.md)

## 风险

- **RK-11 测试集构成**：`zh-num`/`zh-mix` 无真人来源，改用 LtVox 合成（已批准），合成 CER 不得冒充真人 CER；`zh-proper` 用已授权 Genshin 语料，音频不入库、不上云（RK-19）。
- **RK-14 sherpa 构建链**：仅补官方头文件并固定单一 sherpa+ORT 组合；模型与依赖禁放 `/tmp`。
- **RK-12 内存**：ASR 服务 PSS 单独统计（不计入 350 MB），限制 ORT 线程数并记录 Swap 影响。
- **RK-04 许可证**：Zipformer/LtVox 权重仅限本机非商业研究，报告如实标注。
- **诚实证据**：沙箱 E3 不得冒充 E4；`TEST-ASR-001/002/003/004/009` 的正式 PASS 必须来自目标机。

## 本阶段文档

[ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md) ASR 服务进程与数据面契约、[docs/18](../../docs/18-ASR-PROVIDER-DESIGN.md) ASR Provider 设计、[docs/19](../../docs/19-CHINESE-ASR-TEST-SPEC.md) 中文 ASR 测试规范、[03-TEST-REPORT.md](03-TEST-REPORT.md) ASR 测试报告。
