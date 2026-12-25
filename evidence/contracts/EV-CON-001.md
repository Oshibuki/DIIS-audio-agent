# EV-CON-001 类型检查与示例冒烟

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果)

## 范围

仅示例代码（E3，Mock），不代表任何验收测试 PASS。环境见 [EV-ENV-001](../environment/EV-ENV-001.md)。TypeScript 5.9.3。

## 原始结果

```text
$ tsc -p .
exit=0
$ node --experimental-strip-types examples/contract-smoke.ts
PASS SMOKE-001 ASR partial→final 保留 sample range
PASS SMOKE-002 ASR cancel 后无事件且幂等
PASS SMOKE-003 TTS 分段输出
PASS SMOKE-004 LLM 取消
PASS SMOKE-005 Realtime 事件序列
PASS SMOKE-006 Agent 幂等与审批拒绝
PASS SMOKE-007 Barge-in fail-closed 全部拒绝分支
PASS SMOKE-008 Delivery 三态与 exactly-once
PASS SMOKE-009 Fallback 不得静默上云
PASS SMOKE-010 Switching 回滚与迟到事件
total=10 failed=0
```
