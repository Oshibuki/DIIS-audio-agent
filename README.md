# DIIS Coding Agent Handbook

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](docs/00-DOCUMENT-INDEX.md)

**目录**：[从这里开始](#从这里开始) · [当前状态](#当前状态) · [待人工决定](#待人工决定) · [验证命令](#验证命令)

DIIS（Device-Independent Intelligent Speech System）0.3 研发文档包。**这是设计与计划文档，不是已实现的系统。**

## 从这里开始

1. [交接说明](docs/14-CODING-AGENT-HANDOFF.md)
2. [Master Prompt](prompts/MASTER-CODING-AGENT-PROMPT.md)
3. [文档索引](docs/00-DOCUMENT-INDEX.md)

## 当前状态

| 项 | 状态 |
|---|---|
| 阶段 P0–P13 | 未开始 |
| 验收测试 | 全部 PLANNED |
| Mock 冒烟 | 见 [EV-CON-001](evidence/contracts/EV-CON-001.md)，仅覆盖示例代码 |
| 目标设备 / 真实云 API | NOT RUN |

## 待人工决定

ADR-006 至 ADR-009 为 Proposed；见 [Open Questions](docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md)。

## 验证命令

```bash
# 首次校验环境（仓库内已建 .venv 可跳过前两步）
uv venv .venv --python /usr/bin/python3
uv pip install --python .venv/bin/python jsonschema referencing
.venv/bin/python scripts/validate.py

npm install && npx tsc -p . && node --experimental-strip-types examples/contract-smoke.ts
```
Node 需 22.6 或更高。`scripts/bootstrap/generate.py` 为已完成使命的一次性骨架生成器，**禁止重跑**（有防误跑保护）。`scripts/finalize.py` 与 `scripts/validate.py` 已将 `AGENTS.md`、`GLOSSARY.md`、`docs/agents/`、`.workbuddy-ai/`、`.venv/` 排除在 DIIS 版本头强制规则之外（链接与代码围栏仍校验）。
