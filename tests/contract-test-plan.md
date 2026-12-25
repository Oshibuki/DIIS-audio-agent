# 契约测试计划

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [方法](#方法) · [现状](#现状) · [通过条件](#通过条件)

## 范围

TEST-CON-001..008（P2 门禁；`TEST-CON-009` 属 P8），对每个 Provider 实现（含 Mock 与真实 Adapter）运行同一套件。

## 方法

- 类型检查：`npx tsc -p .`。
- Schema：每种事件至少一个合法样本与一个非法样本。
- 行为：生命周期、取消、幂等、epoch、背压、能力声明与实际行为一致。
- 故障注入：连接失败、超时、迟到事件、重复事件、慢消费者。

## 现状

[contract-smoke.ts](../examples/contract-smoke.ts) 仅为起点（SMOKE-001..010），P2 须扩展为正式套件并支持故障注入（现有 Mock 仅 Realtime 支持连接失败注入）。

## 通过条件

见 [验收规范](../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)。
