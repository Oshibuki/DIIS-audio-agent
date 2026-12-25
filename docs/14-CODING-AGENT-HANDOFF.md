# Coding Agent 交接

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[从哪里开始](#从哪里开始) · [当前状态](#当前状态) · [需要人决定](#需要人决定) · [验证本文档包](#验证本文档包)

## 从哪里开始

1. 读 [README](../README.md) → 本文 → [Master Prompt](../prompts/MASTER-CODING-AGENT-PROMPT.md)。
2. 读 [PRD](01-PRODUCT-REQUIREMENTS.md)、[架构](04-SYSTEM-ARCHITECTURE.md)、[接口](03-DIIS-0.3-INTERFACE-SPECIFICATION.md)、[状态机](05-STATE-MACHINES.md)。
3. 执行 [Phase 0](../prompts/PHASE-0-READONLY-AUDIT.md)。

## 当前状态

- 已有：文档、接口、Schema、Mock 示例及其冒烟运行记录（[evidence](../evidence/README.md)）。
- 没有：任何产品实现、任何目标设备测试、任何真实 API 调用。
- 所有阶段状态：未开始。P0 未执行。

## 需要人决定

语言与仓库布局；audio-worker 实现语言；是否启用云端 Provider；Chotu 接入方式；Proposed ADR 的接受或否决。见 [Open Questions](13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md)。

## 验证本文档包

`python3 scripts/validate.py`（需 jsonschema）；`npm install && npx tsc -p . && node --experimental-strip-types examples/contract-smoke.ts`。
