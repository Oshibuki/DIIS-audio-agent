# P2 Contract 与 Mock — Test Report

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [自动化测试](#自动化测试) · [设备测试](#设备测试) · [结果](#结果)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P2 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P2 Contract 与 Mock 实施执行者） |
| 关联任务 | P2.1; P2.2; P2.3; P2.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-CON-001, TEST-CON-002, TEST-CON-003, TEST-CON-004, TEST-CON-005, TEST-CON-006, TEST-CON-007, TEST-CON-008 |
| 相关 Commit | P1 签字 commit `abf98f5`；P2 签字后本地完成 commit（hash 记录于 Issue #3 关闭评论，已 push 至 origin/main） |

## 自动化测试

环境：目标机本机 Deepin 25 / Node.js `v22.12.0` / TypeScript `5.9.3`；等级 E3（自动化测试）。命令与原始输出：

```text
$ ./node_modules/.bin/tsc -p . --noEmit
(exit=0)
$ node --experimental-strip-types examples/contract-smoke.ts
total=10 failed=0
$ node --experimental-strip-types --test "tests/contract/*.test.ts"
ℹ tests 24
ℹ pass 24
ℹ fail 0
$ .venv/bin/python scripts/finalize.py && .venv/bin/python scripts/validate.py
TOTAL_FAIL 0
```

`tests/contract/` 24 个用例覆盖 TEST-CON-001..008、统一故障注入（延迟/超时/丢帧/崩溃/部分结果/迟到旧 epoch/重复幂等键/慢消费者/连接失败）、可移植路径解析器与 UDS 帧/握手单测。证据见 [EV-CON-004..012](../../evidence/contracts/EV-CON-004.md)。

## 设备测试

不适用（P2 无设备项；设备实测自 P3 起）。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-CON-001 | PASS | [EV-CON-004](../../evidence/contracts/EV-CON-004.md) | 五类正式 Mock 方法/事件一致，tsc 0 错误 |
| TEST-CON-002 | PASS | [EV-CON-005](../../evidence/contracts/EV-CON-005.md) | 合法信封通过、必填字段缺失各被拒、schema_revision 握手 |
| TEST-CON-003 | PASS | [EV-CON-006](../../evidence/contracts/EV-CON-006.md) | 重复 100 次副作用=1；create/settle 幂等 |
| TEST-CON-004 | PASS | [EV-CON-007](../../evidence/contracts/EV-CON-007.md) | 旧 generation 帧与反向代次证据拒绝 |
| TEST-CON-005 | PASS | [EV-CON-008](../../evidence/contracts/EV-CON-008.md) | 旧 epoch 丢弃并计数，状态变化=0 |
| TEST-CON-006 | PASS | [EV-CON-009](../../evidence/contracts/EV-CON-009.md) | 11 表 + Barge-in 规则 = 12 类内核，表覆盖 100% |
| TEST-CON-007 | PASS | [EV-CON-010](../../evidence/contracts/EV-CON-010.md) | cancel 后零后续事件且幂等 |
| TEST-CON-008 | PASS | [EV-CON-011](../../evidence/contracts/EV-CON-011.md) | Registry 只认显式 yes，unknown 不匹配，禁静默上云 |
