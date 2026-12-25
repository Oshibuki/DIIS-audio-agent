# P4 ASR Provider — Test Report

> 文档版本 0.4.0 ｜ 状态：In Progress ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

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

当前结果：native **22/22**、contract **53/53**、`check` TOTAL_FAIL 0、`demo:asr` PASS。P4-V5 只改文档与决策记录，测试数字不变；`npm run validate:docs` 仍为 TOTAL_FAIL 0。

## 设备测试

目标设备 E4 待 V7（真引擎接入）与 V9（四子集实测）执行；本报告不把沙箱 E3 结果冒充 E4。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-ASR-001 | NOT RUN | N/A | Partial；E4，待 V9 |
| TEST-ASR-002 | NOT RUN | N/A | Final；E4，待 V9。注意 `EV-ASR-002` 是 V6 sherpa 自检，不是本 TEST 的通过证据 |
| TEST-ASR-003 | NOT RUN | N/A | Streaming；E4，待 V9 |
| TEST-ASR-004 | NOT RUN | N/A | Prime 预滚；E4，待 V9 |
| TEST-ASR-005 | PASS | EV-ASR-005 | E3，沙箱；Mock + 真实服务同一套断言 |
| TEST-ASR-006 | PASS | EV-ASR-006 | E3，沙箱；finalize 3 s±0.5 s TIMEOUT，无迟到 final |
| TEST-ASR-007 | PASS | EV-ASR-007 | E3，沙箱；release 后零事件 |
| TEST-ASR-008 | PASS | EV-ASR-008 | E3，沙箱；reset 后无残留 |
| TEST-ASR-009 | NOT RUN | N/A | ASR 切换契约；E4，待 V9 |

> 引擎崩溃重连（`EV-ASR-006-RECOVERY`）是行为断言补充，`docs/11` 无对应 Test ID，不计入上表 PASS。
