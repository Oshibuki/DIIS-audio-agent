# DIIS Coding Agent Handbook

> 文档版本 0.4.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](docs/00-DOCUMENT-INDEX.md)

**目录**：[从这里开始](#从这里开始) · [当前状态](#当前状态) · [待人工决定](#待人工决定) · [验证命令](#验证命令)

DIIS（Device-Independent Intelligent Speech System）0.3 研发文档包。**这是设计与计划文档，不是已实现的系统。**

## 从这里开始

1. [交接说明](docs/14-CODING-AGENT-HANDOFF.md)
2. [Master Prompt](prompts/MASTER-CODING-AGENT-PROMPT.md)
3. [文档索引](docs/00-DOCUMENT-INDEX.md)

## 当前状态

> 当前阶段状态：P0、P1、P2、P3、P4、P5、P6 已通过；P7–P13 未开始。

| 项 | 状态 |
|---|---|
| 阶段 P0–P13 | P0、P1、P2 已通过（2026-12-25 人工签字，P1、P2 均已 commit + push）；P3 已通过（2026-12-25 人工签字并合并至 `main`，TEST-AUD-004 按 ADR-017 Profile V 通过、Profile U physical USB: NOT COVERED）；P4（ASR Provider）已通过（2026-12-26 人工签字，`TEST-ASR-001..009` 全部 PASS，E3 + E4 分道，已合入 `main`）；P5（TTS Provider）已通过（2026-12-26 人工签字独立门禁，`TEST-TTS-001..007` 全部 PASS，E3/E4/人工三口径分道，`p5/tts-provider` 已推送、合并 `main` 走 PR；设计与验收见 [docs/20](docs/20-TTS-PROVIDER-DESIGN.md)、[docs/21](docs/21-CHINESE-TTS-QUALITY-SPEC.md)、ADR-020、[lifecycle/P5/05](lifecycle/P5/05-PHASE-ACCEPTANCE.md)）；P6（AEC 与 Barge-in）已通过（2026-12-27 人工签字独立门禁，APPROVED；E3 `TEST-BRG-004/005/006` PASS、E4 设备项按 DEC-P6-013 保持 BLOCKED/PLANNED 并以 E3 仿真补充证据披露，`p6/aec-bargein` 已推送、合并 `main` 走 PR；设计与验收见 [docs/22](docs/22-AEC-PROTECTED-BARGE-IN-DESIGN.md)、[docs/23](docs/23-BARGE-IN-TEST-SPECIFICATION.md)、ADR-021、[lifecycle/P6/05](lifecycle/P6/05-PHASE-ACCEPTANCE.md)）；P7–P13 未开始 |
| 验收测试 | P2 `TEST-CON-001..008` 全部 PASS（[EV-CON-004..011](evidence/contracts/EV-CON-004.md)）；P3 `TEST-AUD-001..006` 全部 PASS（`EV-AUD-001..006`，`TEST-AUD-004` 按 ADR-017 Profile V 通过、Profile U NOT COVERED）；P4 `TEST-ASR-001..009` 全部 PASS（E4 `EV-ASR-011..015` + E3 `EV-ASR-005..008`，`TEST-ASR-004` 按 DEC-P4-015 修订口径判 PASS 并保留原字面 FAIL 留痕）；其余阶段 PLANNED |
| Mock 冒烟 | 见 [EV-CON-001](evidence/contracts/EV-CON-001.md)，仅覆盖示例代码；P2 正式 Mock 与契约测试见 `src/testing/mocks/`、`tests/contract/`（证据 [EV-CON-012](evidence/contracts/EV-CON-012.md)） |
| P4 ASR 链路（E3 + E4） | E3：`diis-asr-service` + `FakeAsrEngine` 经 UDS 控制面 + memfd 数据面驱动（socket 父目录 0700），`src/asr/` 客户端与真实服务同一套契约断言（`EV-ASR-001/005..008`）。E4：目标机 sherpa 构建自检（`EV-ASR-002`）、真引擎接入与 endpoint 双轨自测（`EV-ASR-010`）、四子集 E4 实测（`EV-ASR-011..019`，CER 分表：`zh-base` 0.21017 / `zh-num` 0.13035 / `zh-mix` 0.33671 / `zh-proper` 0.33937）、第二候选 Paraformer 非流式同集对比（`EV-ASR-020`，OQ-12 ASR 侧结论）。P4 门禁已获人工签字通过（2026-12-26） |
| 目标设备 / 真实云 API | 目标设备实测已开展：P3 音频 E4（`EV-AUD-001/002/004/005`）与 P4 ASR E4（`EV-ASR-010..020`）；真实云 API（Gemini Live 等）仍 NOT RUN（留 P9/P10） |

## 待人工决定

ADR-001..006、008..021 均已 Accepted；ADR-007 留 P9 入口终裁（AEC 路线已由 ADR-021 Accepted 终裁为路线 A 进程内 WebRTC APM）。各阶段入口需报批事项见 [Open Questions](docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md) 与 [开发路线与行动纲要](docs/16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md) 第 6 节。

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
