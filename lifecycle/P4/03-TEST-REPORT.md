# P4 ASR Provider — Test Report

> 文档版本 0.6.1 ｜ 状态：已通过（人工批准，2026-12-26） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [自动化测试](#自动化测试) · [设备测试](#设备测试) · [结果](#结果)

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
| 相关 Commit | d7a35d9, 70df081, 70b0583, d383b16..0d9b7cf, e415057, 2e21cff, 0709c08, 2cd64b2, 1f84b13, b27d6e6, 00b4d1e, 6b07641, 7b2c8dd, cd3ab26, ad84c94, V11（#53，本切片本地 commit） |

## 自动化测试

沙箱 E3 命令：

```bash
npm run test:native:model-services   # C++ 会话/服务测试
npm run test:contract               # Mock + 真实 diis-asr-service 同一套断言
npm run demo:asr                    # partial → final 文本演示
npm run check                       # typecheck + unit + python + docs/schema
```

当前结果：沙箱 `DIIS_BUILD_SHERPA_ASR=OFF` 下 native `ctest` **9/9**（其中 `diis_asr_tests` **25/25**，多 segment 真引擎用例不编译）、contract TS **53 pass / 3 skipped / 0 fail**（3 skipped 为目标机 opt-in 真引擎测试 `asr-sherpa-service.test.ts`，未设 `DIIS_SHERPA_ASR_TEST=1` 时按设计 SKIP）、`check` TOTAL_FAIL 0、`demo:asr` PASS、python 单测通过。目标机开 `DIIS_BUILD_SHERPA_ASR=ON` 后 `ctest` 同为 **9/9**（`diis_asr_tests` **26/26**，含多 segment 复位回归），opt-in TS 真引擎测试 **3/3 PASS**（`npm run test:sherpa:target`）。

## 设备测试

目标机 E4 已执行 V6 sherpa 独立自检（[EV-ASR-002](../../evidence/asr/EV-ASR-002.md)）、V7 真引擎接入/endpoint 双轨自测（[EV-ASR-010](../../evidence/asr/EV-ASR-010.md)，`scripts/acceptance/sherpa-service-check.sh` 全 PASS：短句 partial+final、纯 endpoint final、迟到 finalize 幂等、4 轮竞争恰 1 final、首 partial 早于音频结束自测、默认 2 线程可配 4、稳态 PSS ≈113.4 MiB、`DT_RPATH` 单一 ORT 抗混链）与 V9 正式四子集 E4 实测（[EV-ASR-011](../../evidence/asr/EV-ASR-011.md) 与 `EV-ASR-016..019`：复用 V7 真引擎链路，`asr_e4_run.sh` 跑 350 条，真人与合成分表出 CER、首字延迟、RTF、终态唯一与稳定性）。

V10 第二候选同集对比（[EV-ASR-020](../../evidence/asr/EV-ASR-020.md)，E4，非 TEST ID）：独立离线运行器 `diis-asr-offline` 用同一批四子集清单/参考/归一化/计分跑 Paraformer-zh int8（非流式，权重 Apache-2.0，DEC-P4-016），CER 为 `zh-base` 0.10056、`zh-num` 0.04655、`zh-mix` 0.21298、`zh-proper` 0.04567（350/350 解码成功，delta vs 主候选 −0.0838 ～ −0.2937）；流式指标一律 `N/A (non-streaming)` 不可横比。OQ-12 ASR 侧结论：流式主链路维持主候选，Paraformer 记为离线/整段可选候选（DEC-P4-017 记录两处计分口径交互诊断）。

`TEST-ASR-004` 按 DEC-P4-015 修订口径（2026-12-25 项目负责人批准）判 **PASS**：有/无 prime 30/30 final 与 partial 一致、delta=0；原字面口径 0.600<0.950 的 FAIL 事实与根因保留留痕（`EV-ASR-014`）。本报告不把自测、V10 非 TEST 对比或沙箱 E3 结果冒充正式 E4 TEST PASS。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-ASR-001 | PASS | EV-ASR-011 | E4，P4-V9 #51；realtime 长句 10/10 ≥1 partial，首字延迟 p50 1694 ms / p95 2013.65 ms；离线全量 346/350，4 条低能量/长静音异常已披露 |
| TEST-ASR-002 | PASS | EV-ASR-012 | E4，P4-V9 #51；350/350 终态唯一=1、final=1、error=0、超时 0；四子集 CER 见 EV-ASR-011 总表 |
| TEST-ASR-003 | PASS | EV-ASR-013 | E4，P4-V9 #51；realtime 10 ms 帧喂入长句 10/10 首 partial 早于音频结束 |
| TEST-ASR-004 | PASS | EV-ASR-014 | E4，P4-V9 #51；按 DEC-P4-015 修订口径（首字不劣化）判 PASS：有/无 prime 30/30 final 与 partial 一致、delta=0；模型首字准确率观察值 0.600（原字面口径 0.600<0.950 的 FAIL 留痕） |
| TEST-ASR-005 | PASS | EV-ASR-005 | E3，沙箱；Mock + 真实服务同一套断言 |
| TEST-ASR-006 | PASS | EV-ASR-006 | E3，沙箱；finalize 3 s±0.5 s TIMEOUT，无迟到 final |
| TEST-ASR-007 | PASS | EV-ASR-007 | E3，沙箱；release 后零事件 |
| TEST-ASR-008 | PASS | EV-ASR-008 | E3，沙箱；reset 后无残留 |
| TEST-ASR-009 | PASS | EV-ASR-015 | E4，P4-V9 #51；fake→sherpa utterance 边界切换，10/10 终态唯一，丢失=0、重复=0 |

> 引擎崩溃重连（`EV-ASR-006-RECOVERY`）与 V7 真引擎双轨自测（`EV-ASR-010`）、V10 第二候选同集对比（`EV-ASR-020`）均是行为断言/切片自测/选型数据补充，`docs/11` 无对应 Test ID，不计入上表 PASS。V9 正式证据编号按 `docs/19` / DEC-P4-012 使用 `EV-ASR-011..015`（汇总）与 `EV-ASR-016..019`（四子集运行）；`TEST-ASR-004` 的口径裁决与判定见 [EV-ASR-014](../../evidence/asr/EV-ASR-014.md) 与 DEC-P4-015。`EV-ASR-020` 只比 CER（非流式无流式指标），不改变上表任何判定。
