# EV-CON-008 TEST-CON-005 Epoch fencing

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果)

## 范围

对应 `TEST-CON-005`；等级 E3。切换 epoch 后旧 epoch 事件丢弃并计数，状态变化=0；Mock 迟到旧 epoch 事件被 fencing 隔离。

## 原始结果

```text
✔ TEST-CON-005 旧 epoch 事件丢弃并计数，状态变化=0
✔ TEST-CON-005 Mock 迟到旧 epoch 事件被 fencing 隔离
```
