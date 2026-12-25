# DIIS Coding Agent Handbook

> 文档版本 0.3.1 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](docs/00-DOCUMENT-INDEX.md)

**目录**：[从这里开始](#从这里开始) · [当前状态](#当前状态) · [待人工决定](#待人工决定) · [验证命令](#验证命令)

DIIS（Device-Independent Intelligent Speech System）0.3 研发文档包。**这是设计与计划文档，不是已实现的系统。**

## 从这里开始

1. [交接说明](docs/14-CODING-AGENT-HANDOFF.md)
2. [Master Prompt](prompts/MASTER-CODING-AGENT-PROMPT.md)
3. [文档索引](docs/00-DOCUMENT-INDEX.md)

## 当前状态

> 当前阶段状态：P0、P1、P2、P3 已通过；P4（ASR Provider）进行中；P5–P13 未开始。

| 项 | 状态 |
|---|---|
| 阶段 P0–P13 | P0、P1、P2 已通过（2026-12-25 人工签字，P1、P2 均已 commit + push）；P3 已通过（2026-12-25 人工签字并合并至 `main`，TEST-AUD-004 按 ADR-017 Profile V 通过、Profile U physical USB: NOT COVERED）；P4（ASR Provider）进行中（沙箱 E3 + 目标机 E4 分离）；P5–P13 未开始 |
| 验收测试 | P2 `TEST-CON-001..008` 全部 PASS（证据 [EV-CON-004..011](evidence/contracts/EV-CON-004.md)，24/24 自动化测试）；其余全部 PLANNED |
| Mock 冒烟 | 见 [EV-CON-001](evidence/contracts/EV-CON-001.md)，仅覆盖示例代码；P2 正式 Mock 与契约测试见 `src/testing/mocks/`、`tests/contract/`（证据 [EV-CON-012](evidence/contracts/EV-CON-012.md)） |
| P4 ASR 沙箱链路（E3） | V1 已落地：真实 `diis-asr-service` + `FakeAsrEngine` 经 UDS 控制面 + memfd 数据面驱动，socket 父目录强制 0700，`src/asr/` 客户端通过同一套 P2 契约断言；V1 范围外的 `prime`/`release`/`reset` 明确返回 `UNSUPPORTED`。证据 [EV-ASR-001](evidence/asr/EV-ASR-001.md)。E4 未跑 |
| 目标设备 / 真实云 API | NOT RUN |

## 待人工决定

ADR-001..006、008..019 均已 Accepted；ADR-007 与 ADR-004 AEC 选型分别留 P9 入口、P6 POC 终裁。各阶段入口需报批事项见 [Open Questions](docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md) 与 [开发路线与行动纲要](docs/16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md) 第 6 节。

## 验证命令

```bash
# 前置：Node 22.12+、Python 3、cmake、ninja（native 测试）
sudo apt-get install -y cmake ninja-build

# 首次校验环境（仓库内已建 .venv 可跳过前两步）
uv venv .venv --python /usr/bin/python3
uv pip install --python .venv/bin/python jsonschema referencing ruff
.venv/bin/python scripts/validate.py

npm install
git config core.hooksPath .githooks   # 启用仓库 pre-commit（npm run check）
npx tsc -p . && node --experimental-strip-types examples/contract-smoke.ts

# P4 ASR（沙箱 E3；无 sherpa、无模型、无声卡）
npm run test:native:model-services   # 构建 diis-asr-service + native 单测
npm run test:contract                # P2 契约套件（Mock + 真实 ASR 客户端）
npm run test:contract:only           # 仅跑契约，复用已构建的 native
npm run demo:asr                     # 一条命令输出 partial → final 文本
```
Node 需 22.12 或更高。`scripts/bootstrap/generate.py` 为已完成使命的一次性骨架生成器，**禁止重跑**（有防误跑保护）。`scripts/finalize.py` 与 `scripts/validate.py` 已将 `AGENTS.md`、`GLOSSARY.md`、`docs/agents/`、`.workbuddy-ai/`、`.venv/` 排除在 DIIS 版本头强制规则之外（链接与代码围栏仍校验）。
