## Agent skills

### Issue tracker

Issues and specs live in GitHub Issues for `Oshibuki/DIIS-audio-agent` (via `gh`). See `docs/agents/issue-tracker.md`.

### Domain docs

Single-context: `GLOSSARY.md` at the repo root and ADRs in `adr/`. See `docs/agents/domain.md`.

### DIIS 文档包治理

- ADR 放 `adr/ADR-NNN-NAME.md`（仓库十节模板 + 更新 `adr/ADR-INDEX.md`），不建 `docs/adr/`。
- **禁止重跑 `scripts/bootstrap/generate.py`**：骨架已于 commit `4b4d514` 生成完毕，重跑会覆盖 Roadmap、`lifecycle/` 与测试矩阵。Roadmap 和 `lifecycle/P*/` 直接手改。
- `scripts/finalize.py` 仅处理 DIIS 文档目录（跳过 `AGENTS.md`、`GLOSSARY.md`、`docs/agents/`、`.workbuddy-ai/`）；只为尚无 `> 文档版本` 头的新文件补版本头与目录（已存在文件增删 `##` 标题后需手工同步其目录行），并重建索引与文档追踪矩阵。
- 文档与 Schema 校验：`.venv/bin/python scripts/validate.py`（首次用 `uv venv .venv --python /usr/bin/python3 && uv pip install --python .venv/bin/python jsonschema referencing ruff`）。
- 新增 Schema：`schemas/` 为 P1 冻结的 5 个 JSON Schema（`validate.py` 冻结清单校验）；新证据 Schema 放 `evidence/<域>/`，见 `evidence/audio/hotplug-evidence.schema.json`。
- 实时 PipeWire 图操作：编写或审查操作/清理实时音频节点的脚本时，先读 [ADR-017](adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) 的 Profile V 安全边界（默认路由快照与 trap 还原、仅精确卸载自建测试节点、严禁触碰物理 Sink 60/Source 61 与他人 `null-sink` 及系统服务）。
- P4 ASR 沙箱链路（E3）：`npm run test:native:model-services`（`-DDIIS_BUILD_MODEL_SERVICES=ON`，`DIIS_BUILD_SHERPA_ASR` 默认 OFF、CI 零 sherpa 依赖）、`npm run test:contract`（Mock + 真实 `src/asr/` 客户端同一套断言）、`npm run demo:asr`（真实 `diis-asr-service` + `FakeAsrEngine`，UDS 控制面 + memfd 数据面，输出 partial→final）。ASR socket 父目录必须是 0700。当前切片与测试状态以 `lifecycle/P4/03-TEST-REPORT.md`、`docs/11`、`docs/18` 为准；沙箱不得产出 CER/准确率（E3 ≠ E4）。目标机真引擎（P4-V7 起）：`DIIS_SHERPA_MODEL_DIR=<持久盘模型目录> scripts/acceptance/sherpa-service-check.sh`（`EV-ASR-010` 自测）或 `DIIS_SHERPA_MODEL_DIR=... npm run test:sherpa:target`（未修改 `src/asr/` 客户端 opt-in 测试，CI 默认 SKIP）。
- 每完成一个 P4/P5 切片：按 `docs/15`「切片收尾清单」执行（同步 `lifecycle/P*` 00–04 → 更新状态镜像 → 按 `CODING_STANDARDS.md` 做两轴评审并修复 → 跑 `scripts/finalize.py` 与 `npm run check` → 评论并关闭 issue → commit/push 需批准）。
- Review 判断标准见 `CODING_STANDARDS.md`（终态事件、恢复状态、事件匹配、测试清理、故障注入、E3/E4 口径）。
- 阶段状态同步（2026-12-25 起强制，见 `docs/15`「阶段状态同步」）：每阶段门禁签字通过或状态变动时，须在同一提交内同步 `README.md`、`docs/14`、`AGENTS.md`、`docs/10` 的 `> 当前阶段状态：...` 规范行（逐字一致）并清除过期措辞；`validate.py` 的 `phase-status-sync` 与 `no-stale-status-phrases` 强制校验，失败即 Documentation Gate 第 11 项不通过。
- 设计评审共识、ADR 状态与逐阶段批准历史（P0–P4 的签字日期、commit、ADR 新增）统一见 `docs/16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md`、`adr/ADR-INDEX.md` 与 `docs/10-ROADMAP-AND-WBS.md`，**不要在本文件重复叙述**。唯一需要在此保留的硬约束：**P4 已人工签字通过；P5 规格基线已批准并发布 spec issue #55（`docs/20`、`docs/21`、ADR-020，裁决见 `lifecycle/P5/04`），实施须走自身规格工单并独立门禁签字，P6 入口要求 P4 与 P5 均签字通过**。

> 当前阶段状态：P0、P1、P2、P3、P4 已通过；P5（TTS Provider）进行中；P6–P13 未开始。
