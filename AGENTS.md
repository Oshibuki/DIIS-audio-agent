## Agent skills

### Issue tracker

Issues and specs live in GitHub Issues for `Oshibuki/DIIS-audio-agent` (via `gh`). See `docs/agents/issue-tracker.md`.

### Domain docs

Single-context: `GLOSSARY.md` at the repo root and ADRs in `adr/`. See `docs/agents/domain.md`.

### DIIS 文档包治理

- ADR 放 `adr/ADR-NNN-NAME.md`（仓库十节模板 + 更新 `adr/ADR-INDEX.md`），不建 `docs/adr/`。
- **禁止重跑 `scripts/bootstrap/generate.py`**：骨架已于 commit `4b4d514` 生成完毕，重跑会覆盖 Roadmap、`lifecycle/` 与测试矩阵。Roadmap 和 `lifecycle/P*/` 直接手改。
- `scripts/finalize.py` 仅处理 DIIS 文档目录（跳过 `AGENTS.md`、`GLOSSARY.md`、`docs/agents/`、`.workbuddy-ai/`）；只为尚无 `> 文档版本` 头的新文件补版本头与目录（已存在文件增删 `##` 标题后需手工同步其目录行），并重建索引与文档追踪矩阵。
- 文档与 Schema 校验：`.venv/bin/python scripts/validate.py`（首次用 `uv venv .venv --python /usr/bin/python3 && uv pip install --python .venv/bin/python jsonschema referencing`）。
- 新增 Schema：`schemas/` 为 P1 冻结的 5 个 JSON Schema（`validate.py` 冻结清单校验）；新证据 Schema 放 `evidence/<域>/`，见 `evidence/audio/hotplug-evidence.schema.json`。
- 实时 PipeWire 图操作：编写或审查操作/清理实时音频节点的脚本时，先读 [ADR-017](adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) 的 Profile V 安全边界（默认路由快照与 trap 还原、仅精确卸载自建测试节点、严禁触碰物理 Sink 60/Source 61 与他人 `null-sink` 及系统服务）。
- P4 ASR 沙箱链路（E3）：`npm run test:native:model-services`（`-DDIIS_BUILD_MODEL_SERVICES=ON`，`DIIS_BUILD_SHERPA_ASR` 默认 OFF、CI 零 sherpa 依赖）、`npm run test:contract`（Mock + 真实 `src/asr/` 客户端同一套断言）、`npm run demo:asr`（真实 `diis-asr-service` + `FakeAsrEngine`，UDS 控制面 + memfd 数据面，输出 partial→final）。ASR socket 父目录必须是 0700。当前切片与测试状态以 `lifecycle/P4/03-TEST-REPORT.md`、`docs/11`、`docs/18` 为准；沙箱不得产出 CER/准确率（E3 ≠ E4）。目标机真引擎（P4-V7 起）：`DIIS_SHERPA_MODEL_DIR=<持久盘模型目录> scripts/acceptance/sherpa-service-check.sh`（`EV-ASR-010` 自测）或 `DIIS_SHERPA_MODEL_DIR=... npm run test:sherpa:target`（未修改 `src/asr/` 客户端 opt-in 测试，CI 默认 SKIP）。
- 每完成一个 P4/P5 切片：同步 `lifecycle/P*/00-PHASE-PLAN.md`、`02-IMPLEMENTATION-LOG.md`、`03-TEST-REPORT.md`、`04-DEVIATIONS-AND-DECISIONS.md`；按 `docs/agents/issue-tracker.md` 评论并关闭对应 issue；跑 `scripts/finalize.py` 与 `npm run validate:docs`；push。`scripts/finalize.py` 不会改 `lifecycle/` 的状态与测试结果，必须手改。
- Review 判断标准见 `CODING_STANDARDS.md`（终态事件、恢复状态、事件匹配、测试清理、故障注入、E3/E4 口径）。
- 阶段状态同步（2026-12-25 起强制，见 `docs/15`「阶段状态同步」）：每阶段门禁签字通过或状态变动时，须在同一提交内同步 `README.md`、`docs/14`、`AGENTS.md`、`docs/10` 的 `> 当前阶段状态：...` 规范行（逐字一致）并清除过期措辞；`validate.py` 的 `phase-status-sync` 与 `no-stale-status-phrases` 强制校验，失败即 Documentation Gate 第 11 项不通过。
- 设计评审已完成（2026-12-25 Round 1–4，Q1–Q21）：共识在 `GLOSSARY.md` 与 `adr/ADR-010..016.md`（除 ADR-007 留 P9 终裁外均已 Accepted）；P0 门禁批准后新增 `adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md`（修订 `TEST-AUD-004` 无 USB 声卡口径，判据随 P1 门禁签字生效）；总体路线与逐阶段行动纲要在 `docs/16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md`。P0 已于 2026-12-25 人工批准通过（本地 commit 不 push），P1 架构与接口冻结已于 2026-12-25 人工批准通过并 commit/push（含新增 `docs/17-COMPATIBILITY-POLICY.md` 与 ADR-001..017 裁决，ADR-017 口径随 P1 签字生效），P2 Contract 与 Mock 已于 2026-12-25 人工批准通过并 commit/push（正式契约内核、五类 Mock、配置路径解析器、契约测试套件与阶段状态同步治理规则），P3 Linux Audio POC 已于 2026-12-25 人工批准通过并合并至 `main`（`TEST-AUD-004` 按 ADR-017 Profile V 通过、Profile U physical USB: NOT COVERED），**当前进入 P4 ASR Provider**（ADR-019 冻结 ASR 服务进程与数据面契约；沙箱只产 E3，E4 在目标机执行）。

> 当前阶段状态：P0、P1、P2、P3 已通过；P4（ASR Provider）进行中；P5–P13 未开始。
