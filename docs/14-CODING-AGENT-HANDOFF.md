# Coding Agent 交接

> 文档版本 0.4.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[从哪里开始](#从哪里开始) · [当前状态](#当前状态) · [需要人决定](#需要人决定) · [验证本文档包](#验证本文档包)

## 从哪里开始

1. 读 [README](../README.md) → 本文 → [Master Prompt](../prompts/MASTER-CODING-AGENT-PROMPT.md)。
2. 读 [PRD](01-PRODUCT-REQUIREMENTS.md)、[架构](04-SYSTEM-ARCHITECTURE.md)、[接口](03-DIIS-0.3-INTERFACE-SPECIFICATION.md)、[状态机](05-STATE-MACHINES.md)。
3. 执行 [Phase 0](../prompts/PHASE-0-READONLY-AUDIT.md)。

## 当前状态

> 当前阶段状态：P0、P1、P2、P3、P4、P5、P6 已通过；P7–P13 未开始。

- 已有：文档、接口、Schema、Mock 示例及其冒烟运行记录（[evidence](../evidence/README.md)）；P0 六份只读调查报告；P1 冻结契约与 `docs/17` 兼容性策略（已 commit + push 至 origin/main）；P2 正式契约内核、五类 Mock、配置路径解析器与契约测试套件（见 `lifecycle/P2/`，已 commit + push 至 origin/main）。
- 没有：真实云 API 调用（Gemini Live 等留 P9/P10）；目标机实测自 P4-V6 起逐步开展，当前证据见 [lifecycle/P4/03-TEST-REPORT.md](../lifecycle/P4/03-TEST-REPORT.md)。
- 阶段进展：P0、P1、P2、P3 已于 2026-12-25 人工签字通过（P3 已合并至 `main`，TEST-AUD-004 按 ADR-017 Profile V 通过、Profile U physical USB: NOT COVERED）；P4（ASR Provider）已于 2026-12-26 人工签字通过：`TEST-ASR-001..009` 全部 PASS（E4 `EV-ASR-011..015` + E3 `EV-ASR-005..008`），设计裁决见 [ADR-019](../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md)、设计见 [docs/18](18-ASR-PROVIDER-DESIGN.md)、测试口径见 [docs/19](19-CHINESE-ASR-TEST-SPEC.md)，验收与签字记录见 [lifecycle/P4/05-PHASE-ACCEPTANCE.md](../lifecycle/P4/05-PHASE-ACCEPTANCE.md)，交接见 [lifecycle/P4/06-NEXT-PHASE-HANDOFF.md](../lifecycle/P4/06-NEXT-PHASE-HANDOFF.md)；P5（TTS Provider）已通过（2026-12-26 人工签字，APPROVED）：规格基线发布为 spec issue #55（2026-12-26 `/to-spec`）；实施切片 #56–#68（P5-V1..V13）已全部合入集成分支 `p5/tts-provider` 并推送，经两轴评审修复，`TEST-TTS-001..007` 全部 PASS（E4 `EV-TTS-003..007` + E3 `EV-TTS-009/010`），#68 全量回归全绿，设计裁决见 [ADR-020](../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md)、设计见 [docs/20](20-TTS-PROVIDER-DESIGN.md)、音质评估规范见 [docs/21](21-CHINESE-TTS-QUALITY-SPEC.md)，验收签字与交接见 [lifecycle/P5/05-PHASE-ACCEPTANCE.md](../lifecycle/P5/05-PHASE-ACCEPTANCE.md)（2026-12-26 人工签字通过，APPROVED）与 [lifecycle/P5/06-NEXT-PHASE-HANDOFF.md](../lifecycle/P5/06-NEXT-PHASE-HANDOFF.md)；P6（AEC 与 Barge-in）已通过（2026-12-27 人工签字，APPROVED）：规格基线为 spec issue #69（`docs/22`/`docs/23` + ADR-021 Accepted 路线 A）；实施切片 #70–#80（P6-V1..V11）已全部合入集成分支 `p6/aec-bargein` 并推送，经两轴评审与增量修复，E3 `TEST-BRG-004/005/006` PASS（EV-BRG-004/005/006）、E4 设备项按 DEC-P6-013 保持 BLOCKED/PLANNED 并以 E3 软件仿真补充证据（EV-BRG-SIM-001/002，非 E4），全量回归全绿，设计裁决见 [ADR-021](../adr/ADR-021-AEC-ENGINE-ROUTE.md)、设计见 [docs/22](22-AEC-PROTECTED-BARGE-IN-DESIGN.md)、测试规范见 [docs/23](23-BARGE-IN-TEST-SPECIFICATION.md)，验收签字与交接见 [lifecycle/P6/05-PHASE-ACCEPTANCE.md](../lifecycle/P6/05-PHASE-ACCEPTANCE.md) 与 [lifecycle/P6/06-NEXT-PHASE-HANDOFF.md](../lifecycle/P6/06-NEXT-PHASE-HANDOFF.md)；P4、P5、P6 均已签字，P7 入口条件满足；P7–P13 未开始。状态同步规则见 [docs/15 阶段状态同步](15-DOCUMENT-LIFECYCLE-MANAGEMENT.md)。

## 需要人决定

已定（见 ADR-010 至 ADR-015）：目标设备为本机 7840HS（物理 HDA 为测试源/汇）；本地优先 Route A，Gemini Live 为允许 BLOCKED 的可选支线；`voice-runtime` TS/Node 22+（`src/` 布局）+ `audio-worker` C++20（`native/` 布局），测试用 Node 内置 `node:test`；Chotu 外部独立 TTS 服务适配；P4/P5 可并行；非语音停止/审批用回环 Web + CLI（ADR-013）；LLM 走本地 Magpie 网关（`location: "cloud"`，`model` 无默认值须手动指定，ADR-014），`TEST-SEC-002` 双 profile 口径（ADR-015）；测试素材复用本机 Common Voice 语料、插话/回放在真机实录；AEC 引擎已由 ADR-021 终裁为路线 A 进程内 WebRTC APM（P6 已完成，源码构建免 sudo）。

Agent Gateway 已定（[ADR-016](../adr/ADR-016-AGENT-GATEWAY-ACP-PROFILES.md)）：通用 ACP v1 Adapter 为主力 + 可移植 Agent Profile（相对路径/`~` 与 `${HOME}` 变量/`search_path` 裸名解析，禁硬编码用户名绝对路径），Codex 走 `codex-acp`、Claude Code 走 `claude-agent-acp`（P11 入口报批安装）、CodeBuddy 走 `codebuddy --acp`，权限只回 once 并走 ADR-013 非语音审批。

仍待办或需届时批准/指定：P8/P10 由用户手动指定 Magpie `model` 并提供所需凭证引用；P11 `claude-agent-acp` npm 包安装批准；ADR-007 在 P9 入口终裁；USB 声卡已确认无硬件，`TEST-AUD-004` 改按 ADR-017 Profile V 替代口径（判据随 P1 门禁签字生效）；模型权重下载批准（若 P0 盘点确认本地缺失）。总体开发顺序与行动步骤见 [开发路线与行动纲要](16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md)。见 [Open Questions](13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md)。

## 验证本文档包

`python3 scripts/validate.py`（需 jsonschema）；`npm run check`（lint + Python lint（`ruff`，配置 `ruff.toml`）+ typecheck + unit + Python + 文档/Schema 校验）；native 与契约测试见下节。`validate.py` 另强制校验硬编码用户家目录路径（`no-hardcoded-user-home-paths`）与证据台账/引用完整性（`evidence-ledger-covers-records`、`evidence-references-exist`）。

P4 ASR 沙箱链路（E3）：`npm run test:native:model-services`、`npm run test:contract`、`npm run demo:asr`。三者均不需要 sherpa、模型或声卡；`DIIS_BUILD_SHERPA_ASR` 默认 OFF。ASR socket 父目录必须 0700。当前切片与测试状态以 [lifecycle/P4/03-TEST-REPORT.md](../lifecycle/P4/03-TEST-REPORT.md)、[docs/11](11-ACCEPTANCE-TEST-SPECIFICATION.md)、[docs/18](18-ASR-PROVIDER-DESIGN.md) 为准；E3 ≠ E4。

P5 TTS 规格基线：`src/tts/` 与 `native/services/tts-ltvox/` 已实现（P5-V1..V13 合入 `p5/tts-provider`，门禁签字通过），实现与验收口径以 [docs/20](20-TTS-PROVIDER-DESIGN.md)、[docs/21](21-CHINESE-TTS-QUALITY-SPEC.md) 与 [ADR-020](../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md) 为准（裁决与偏差见 [lifecycle/P5/04](../lifecycle/P5/04-DEVIATIONS-AND-DECISIONS.md)）。注意二进制名为 `diis-tts-ltvox-service`（每 session 独占子进程），`DIIS_BUILD_LTVOX_TTS` 默认 OFF，上游经 `LTVOX_UPSTREAM_DIR` 只读引用（pin `811d669`）且严禁复制 kit 代码；E4 播放需用 P5 补齐的 `pipewire_playback_sink` 与背压/generation 过滤驱动，不能裸调 `PlaybackController::submit`（P3 环满 drop-oldest 且 `explicit_stop` 不可逆）。

每个切片完成后：按 [docs/15 切片收尾清单](15-DOCUMENT-LIFECYCLE-MANAGEMENT.md#切片收尾清单) 执行（同步 `lifecycle/P*` 00–04 → 跑 `scripts/finalize.py` 与 `npm run check` → 评论并关闭 issue → 再 push）。
