# EV-CON-011 TEST-CON-008 Capability Negotiation

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果)

## 范围

对应 `TEST-CON-008`；等级 E3。`ProviderRegistry.match` 只接受显式 `"yes"`，`unknown`/`no` 不匹配；`local_only` 排除 cloud 标签；`FallbackPolicy` 禁止未授权静默上云。

## 原始结果

```text
✔ TEST-CON-008 Registry.match 只接受显式 yes，unknown 按 no 处理
✔ TEST-CON-008 unknown 能力不匹配，且禁止静默上云
```
