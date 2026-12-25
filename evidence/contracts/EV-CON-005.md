# EV-CON-005 TEST-CON-002 Event Envelope

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果)

## 范围

对应 `TEST-CON-002`；等级 E3。合法信封通过、每个必填字段缺失各被拒、协议版本/epoch/时间戳/payload 非法被拒、未知事件类型忽略并计数；UDS 长度前缀帧与 `schema_revision=1` 握手校验。

## 原始结果

```text
✔ TEST-CON-002 合法信封通过且每个必填字段缺失各被拒
✔ TEST-CON-002 未知事件类型忽略并计数；已知类型集合完整
✔ TEST-CON-002 UDS 握手携带 protocol_version 与 schema_revision=1
```
