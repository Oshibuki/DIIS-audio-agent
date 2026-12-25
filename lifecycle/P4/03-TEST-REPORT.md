# P4 ASR Provider — Test Report

> 文档版本 0.4.1 ｜ 状态：In Progress ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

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
| 相关 Commit | d7a35d9, 70df081, 70b0583, d383b16..0d9b7cf, e415057, 2e21cff, 0709c08, V5（#49） |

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

目标机 E4 已执行 V6 sherpa 独立自检（[EV-ASR-002](../../evidence/asr/EV-ASR-002.md)）与 V7 真引擎接入/endpoint 双轨自测（[EV-ASR-010](../../evidence/asr/EV-ASR-010.md)，`scripts/acceptance/sherpa-service-check.sh` 全 PASS：短句 partial+final、纯 endpoint final、迟到 finalize 幂等、4 轮竞争恰 1 final、首 partial 早于音频结束自测、默认 2 线程可配 4、稳态 PSS ≈113.4 MiB、`DT_RPATH` 单一 ORT 抗混链）。V7 不产 CER，正式四子集 E4 实测仍待 V8/V9；本报告不把自测或沙箱 E3 结果冒充正式 E4 TEST PASS。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-ASR-001 | NOT RUN | N/A | Partial；E4，待 V9（V7 短句 partial 自测见 EV-ASR-010，非正式判定） |
| TEST-ASR-002 | NOT RUN | N/A | Final；E4，待 V9。`EV-ASR-002` 是 V6 sherpa 自检、`EV-ASR-010` 是 V7 自测，均非本 TEST 正式通过证据 |
| TEST-ASR-003 | NOT RUN | N/A | Streaming；E4，待 V9（V7 首 partial 早于音频结束自测见 EV-ASR-010，非正式判定） |
| TEST-ASR-004 | NOT RUN | N/A | Prime 预滚；E4，待 V9 |
| TEST-ASR-005 | PASS | EV-ASR-005 | E3，沙箱；Mock + 真实服务同一套断言 |
| TEST-ASR-006 | PASS | EV-ASR-006 | E3，沙箱；finalize 3 s±0.5 s TIMEOUT，无迟到 final |
| TEST-ASR-007 | PASS | EV-ASR-007 | E3，沙箱；release 后零事件 |
| TEST-ASR-008 | PASS | EV-ASR-008 | E3，沙箱；reset 后无残留 |
| TEST-ASR-009 | NOT RUN | N/A | ASR 切换契约；E4，待 V9 |

> 引擎崩溃重连（`EV-ASR-006-RECOVERY`）与 V7 真引擎双轨自测（`EV-ASR-010`）均是行为断言/切片自测补充，`docs/11` 无对应 Test ID，不计入上表 PASS。V9 正式证据编号已按 `docs/19` 修正为 `EV-ASR-011..015`（汇总）与 `EV-ASR-016..019`（四子集运行）。
