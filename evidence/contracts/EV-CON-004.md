# EV-CON-004 TEST-CON-001 Provider Interface 一致性

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原始结果](#原始结果)

## 范围

对应 `TEST-CON-001`；等级 E3（自动化测试，Node 22 内置 `node:test` + `node --experimental-strip-types`）。五类正式 Mock（`src/testing/mocks/`）方法与事件符合 `schemas/diis-v0.3.schema.ts` 契约，`tsc -p . --noEmit` 0 错误。环境见 [EV-ENV-001](../environment/EV-ENV-001.md)。

## 原始结果

```text
$ ./node_modules/.bin/tsc -p . --noEmit
(exit=0)
$ node --experimental-strip-types --test "tests/contract/*.test.ts"
✔ TEST-CON-001 五类 Provider 接口方法与 capabilities 一致
```
