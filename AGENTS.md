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
- 设计评审已完成（2026-12-25 Round 1–4，Q1–Q21）：共识在 `GLOSSARY.md` 与 `adr/ADR-010..016.md`（除 ADR-007 留 P9 终裁外均已 Accepted）；总体路线与逐阶段行动纲要在 `docs/16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md`。产品代码未开始；P0 只读调查在纲要最终确认后执行并停在 P0 门禁等人工签字。
