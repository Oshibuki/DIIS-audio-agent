# P3 Linux Audio POC — Test Report

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [自动化测试](#自动化测试) · [设备测试](#设备测试) · [结果](#结果)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P3 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | 未指派 |
| 关联任务 | P3.1; P3.2; P3.3; P3.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-AUD-001, TEST-AUD-002, TEST-AUD-003, TEST-AUD-004, TEST-AUD-005, TEST-AUD-006 |
| 相关 Commit | N/A |

## 自动化测试

ring buffer 单测

## 设备测试

30 分钟采集与热插拔实测

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-AUD-001 | NOT RUN | N/A | |
| TEST-AUD-002 | NOT RUN | N/A | |
| TEST-AUD-003 | PASS (E3) | EV-AUD-003 | 沙箱自动化：阻塞 3 s 后首帧与二次溢出均标记（docs/11 不要求设备测试） |
| TEST-AUD-004 | NOT RUN | N/A | 需目标机 Profile U/V（ADR-017） |
| TEST-AUD-005 | PARTIAL (E3) | EV-AUD-005 | Fake 10 循环 generation 递增与旧代拒绝；E4 设备切换待目标机 |
| TEST-AUD-006 | PASS (E3) | EV-AUD-006 | 沙箱自动化：容量 512 有界，PSS 增量 4164 KB ≤ 5 MB（docs/11 不要求设备测试） |
