# P4 ASR Provider — Implementation Log

> 文档版本 0.6.1 ｜ 状态：已通过（人工批准，2026-12-26） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [记录](#记录)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P4 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | OpenHands AI（P4 ASR Provider 实施执行者） |
| 关联任务 | P4.1; P4.2; P4.3; P4.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-ASR-001, TEST-ASR-002, TEST-ASR-003, TEST-ASR-004, TEST-ASR-005, TEST-ASR-006, TEST-ASR-007, TEST-ASR-008, TEST-ASR-009 |
| 相关 Commit | 0f837cc, ab839a5, 4e09fb3, d7a35d9, 70df081, 70b0583, d383b16..0d9b7cf, e415057, 2e21cff, 0709c08, 2cd64b2, 1f84b13, b27d6e6, 00b4d1e, 6b07641, cd520f6, 7b2c8dd, cd3ab26, 1a53932, ad84c94, V11（#53，本切片本地 commit） |

## 记录

P4 已完成并获项目负责人人工签字通过（2026-12-26）：泳道 A 的 V0–V5 已完成（V5 完成控制面消息表/字段/状态迁移/capabilities、归一化与指标脚本映射、决策记录对齐）。泳道 B 的 V6–V10 已完成（EV-ASR-002、EV-ASR-010、EV-ASR-011..019、EV-ASR-020 与 `evidence/asr/corpus/` 四份清单；V9 `TEST-ASR-001/002/003/004/009` PASS（`TEST-ASR-004` 按 DEC-P4-015 修订口径判 PASS，原字面口径 FAIL 留痕）；V10 第二候选同集对比产出 OQ-12 ASR 可裁决结论，DEC-P4-016/017；retro 落地 `1a53932`；retro 二期 `ebe7649`）。泳道 C 的 V11（#53）已完成：`05` 验收自检十三项与人工签字记录已回填、`06` 交接已生效，`docs/11/13/18/19`、`tests/acceptance-test-matrix.md`、RK-11/RK-14 与四份状态镜像已对齐，`finalize.py` + `npm run check` 通过。

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-25 | V0 帧环共享模块 | `native/common/frame_ring/`、`native/audio-worker/` | 预重构，供 audio-worker 与 ASR 复用 | audio-worker 全绿 | 0f837cc |
| 2026-12-25 | V4 评测与证据工具链 | `scripts/acceptance/`、`schemas/asr/`、`tests/python/` | 冻结归一化/CER/延迟/清单口径 | E4 运行手册与工具就绪 | ab839a5 |
| 2026-12-25 | V6 目标机 sherpa 自检 | `native/services/asr/selfcheck/`、`evidence/asr/EV-ASR-002.md` | 前置证伪 RK-14（头文件/ORT 混链） | 单一 sherpa 1.13.8 + ORT 1.28.2，独立自检输出非空文本 | 4e09fb3 |
| 2026-12-25 | V1 最小端到端链路（假引擎） | `native/services/asr/`、`src/asr/`、`tests/contract/` | 打通 UDS + memfd、48k→16k、partial→final | `demo:asr` 可用；契约套件首次对真实客户端通过 | d7a35d9, 70df081, 70b0583 |
| 2026-12-25 | V2 会话生命周期 | `src/asr/`、`native/services/asr/session.cpp`、`tests/contract/` | prime/claim/release/reset/close、epoch/generation、背压 | `TEST-ASR-005/007/008` E3 PASS | d383b16..0d9b7cf |
| 2026-12-25 | V3 异常路径 | `src/asr/`、`native/services/asr/`、`tests/contract/` | finalize 超时与引擎崩溃单次重连 | `TEST-ASR-006` E3 PASS；崩溃恢复行为断言补充 | e415057, 2e21cff |
| 2026-12-25 | 文档同步 | `docs/00`、`traceability/`、`docs/13`、`docs/18`、`evidence/asr/` | 索引、追踪矩阵、证据计数与验收措辞对齐 | `validate.py` TOTAL_FAIL 0 | 0709c08 |
| 2026-12-25 | V5 文档与实现对齐 | `docs/18`、`docs/05`、`docs/11`、`docs/19`、`scripts/acceptance/asr_metrics.py`、`lifecycle/P4/` | 控制面消息表/字段/状态迁移/capabilities 逐字对齐；归一化与指标脚本映射（补 p50/p95 汇总）；决策记录补构建开关与重采样归属；引擎语义留 V11 | 文档与 V1–V4 沙箱实现一致，`validate.py` TOTAL_FAIL 0 | 2cd64b2, 1f84b13 |
| 2026-12-25 | V7 真引擎接入与 endpoint 双轨 | `native/services/asr/sherpa_engine.*`、`sherpa/SherpaOnnxPrebuilt.cmake`、`session.cpp`、`service.*`、`main.cpp`、`cli/asr_harness.cpp`、`tests/contract/asr-sherpa-service.test.ts`、`scripts/acceptance/sherpa-service-check.sh`、`scripts/acceptance/asr_e4_run.sh`、`evidence/asr/EV-ASR-010.md` | 在 `IAsrEngine` 接缝落地真引擎且不改客户端/IPC；保证 endpoint 与 finalize 竞争恰一个 final | #48 五条 AC 全 PASS（E4 `EV-ASR-010`，不产 CER）；`TEST-ASR-001/002/003/004/009` 保持 NOT RUN；修正 `docs/19` 证据编号冲突与 `asr_e4_run.sh` 真引擎启动参数 | b27d6e6, 00b4d1e |
| 2026-12-25 | V8 四子集语料 | `scripts/acceptance/build_asr_corpus.py`、`evidence/asr/corpus/`、`scripts/validate.py` | 落盘四份冻结口径清单与目标机音频 | 350 条清单通过 Schema 与音频解析核验，`validate.py` TOTAL_FAIL 0；DEC-P4-014 | 6b07641 |
| 2026-12-25 | V9 目标机 E4 实测 | `scripts/acceptance/asr_e4_run.sh`、`asr_e4_report.py`、`asr_e4_tests.py`、`native/services/asr/cli/asr_harness.cpp`、`evidence/asr/EV-ASR-011..019.md`、`docs/11`、`lifecycle/P4/` | 复用 V7 真引擎链路跑四子集与五项 TEST；修复 harness 未挂接 events_fp 导致 events.jsonl 为空的缺陷；补 CPU/RTF 采集与 prime/切换编排 | 001/002/003/004/009 PASS（E4），004 按 DEC-P4-015 修订口径判 PASS（原字面口径 0.600<0.950 的 FAIL 留痕） | 7b2c8dd |
| 2026-12-25 | V10 第二候选同集对比 | `native/services/asr/cli/asr_offline.cpp`、`native/services/asr/CMakeLists.txt`、`scripts/acceptance/asr_paraformer_compare.py`、`evidence/asr/EV-ASR-020.md`、`evidence/asr/raw/EV-ASR-020-*`、`docs/13`、`docs/19`、`lifecycle/P4/` | 用独立离线运行器 `diis-asr-offline` 对四子集跑 Paraformer-zh int8（非流式），同清单/同参考/同归一化/同计分产出 OQ-12 对比数据；不改 V7 冻结的流式服务契约 | CER 四子集：`zh-base` 0.10056、`zh-num` 0.04655、`zh-mix` 0.21298、`zh-proper` 0.04567（350/350 ok，delta −0.0838 ～ −0.2937）；流式指标 `N/A (non-streaming)`；OQ-12 ASR 结论落定（主链路维持流式主候选），DEC-P4-016/017 | cd3ab26 |
| 2026-12-25 | V11 阶段门禁收尾与文档最终对齐 | `lifecycle/P4/05`、`06`、`00`–`04`、`lifecycle/PHASE-GATES.md`、`lifecycle/P0/RISK-REGISTER.md`、`tests/acceptance-test-matrix.md`、`docs/10`、`11`、`13`、`14`、`15`、`16`、`18`、`19`、`README.md`、`AGENTS.md`、`CODING_STANDARDS.md`、`scripts/_data.py`、`scripts/acceptance/asr-device-acceptance.md`、`evidence/asr/EV-ASR-002/010/020.md` | E4 回填与门禁最终对齐：写验收自检十三项与人工签字栏（**未伪造签字**）、写交接接口/配置/已知坑、门禁项数 11→13 对齐 `docs/15`、回填 P3/P4 矩阵、RK-11/RK-14 状态与残余披露、四份状态镜像与过期措辞清理、旧「首字保留率」措辞收敛为「首字不劣化 + 模型首字准确率观察项」 | 执行者侧自检全通过，`finalize.py` + `npm run check` TOTAL_FAIL 0 | `64de045` |
| 2026-12-26 | P4 门禁人工签字与状态镜像同步 | `lifecycle/P4/00`–`06`、`README.md`、`docs/10`、`14`、`16`、`18`、`AGENTS.md` | 回填人工签字记录（项目负责人批准通过 2026-12-26）、`lifecycle/P4/00`–`06` 状态改「已通过（人工批准，2026-12-26）」、四份状态镜像同步为「P0–P4 已通过；P5 待开工」、P4 交接生效 | `validate.py` TOTAL_FAIL 0 | 随本次签字提交 |
