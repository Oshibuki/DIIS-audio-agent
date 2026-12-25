# P1 架构和接口冻结 — Next Phase Handoff

> 文档版本 0.3.0 ｜ 状态：已通过（人工批准，2026-12-25） ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [交接给 P2](#交接给-p2)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P1 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P1 架构与接口冻结审查执行者） |
| 关联任务 | P1.1; P1.2; P1.3; P1.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md)（ADR-001 至 ADR-017） |
| 关联测试 | 文档审查（无独立 Test ID） |
| 相关 Commit | P0 基线 commit `b912777733925f2fdb79efba9336374b984f96d3`；P1 签字后本地完成 commit（hash 记录于 Issue #2 关闭评论，已 push 至 origin/main） |

## 交接给 P2

状态：**交接已生效**——`lifecycle/P1/05-PHASE-ACCEPTANCE.md` 已于 2026-12-25 获项目负责人人工签字批准，P1 本地 commit 与 push 已完成、Issue #2 已关闭，P2 可依据下节冻结契约开工。

| 项 | 内容 |
|---|---|
| 已完成 | P1.1 文档与接口冻结审查（TS 类型 + 5 个 JSON Schema 原样冻结，`schema_revision` 初值 `1`）；P1.2 ADR-001..017 裁决（无未裁决阻塞项）；P1.3 TS ESM Node.js ≥22.12 与 C++20 CMake/Ninja 布局及骨架（19 个目录，零业务代码）；P1.4 `docs/17` 兼容性、路径与 Agent Profile 规范；工具链自检（tsc、SMOKE 10/10、CMake configure、validate.py）通过并记入 EV-CON-003 |
| 未完成与已知问题 | P1 人工签字、本地 commit 与 push、Issue #2 关闭均已完成；ADR-017 判据自 P1 签字才生效（RK-18 Open，`TEST-AUD-004` 保持 PLANNED）；ADR-007 传输终裁留 P9 入口、AEC 选型留 P6 POC；RK-14 sherpa 头文件缺失（P4 入口报批）、RK-12 内存余量、RK-16 FlClash TUN 归因仍 Open；Magpie 网关未运行且 `model` 未指定（P8 前由用户启动并指定）；P1 尚未编写正式 `src/core` 与正式 Mock（属 P2 工作，非 P1 欠账） |
| 下阶段输入 | 冻结契约：`schemas/diis-v0.3.schema.ts` 与 5 个 `schemas/*.schema.json`（`protocol_version` 精确 `"0.3"`）、`docs/03`（含 P1 冻结绑定说明）、`docs/04`、`docs/05`、`docs/06`、`docs/17`、`adr/ADR-003`/`ADR-008`/`ADR-013`–`ADR-016`；既有示例 `examples/*.ts` 与 `tests/contract-test-plan.md` |
| 更新清单 | `README.md`（补 P2 快速命令与目录说明）、`docs/10`（P1 已通过、P2 进行中）、`docs/00-DOCUMENT-INDEX.md`（由 `finalize.py` 生成）、`traceability/DOCUMENT-TRACEABILITY.md`（由 `finalize.py` 生成）与 `traceability/REQUIREMENT-TRACEABILITY.md`、`docs/13`（新增 P2 `EV-CON-*`）、`tests/contract-test-plan.md`（映射 `TEST-CON-001..009` 至具体测试文件）、`tests/acceptance-test-matrix.md`、`lifecycle/P2/00`–`06`、`AGENTS.md` 当前阶段说明 |

P2 实施硬性提示（源自 P1 审查，务必遵守）：
1. **正式 Mock 与源码落点**：在 `src/core/`、`src/ipc/`、`src/config/`、`src/testing/mocks/` 实现契约内核、UDS 编解码与五类故障注入 Mock；`examples/mock-*.ts` 改为指向 `src/testing/mocks/` 的轻量 re-export。修改后必须确保 `examples/mock-realtime-provider.ts` 不 import ASR/TTS（`validate.py` 的 `realtime-mock-no-asr-tts-import` 检查），且 `RealtimeSpeechProvider` 不继承 `ASRProvider`/`TTSProvider`、代码不 import 任何厂商 SDK（`validate.py` 检查）。
2. **配置与路径校验位置**：配置 Schema 与 Agent Profile 校验代码写在 `src/config/`（TS），**禁止往 `schemas/` 新增第 6 个 `.json`**（`validate.py` 硬编码 `len(S)==5`）。必须实现可移植路径解析器单元测试（覆盖相对路径、`~`/`${HOME}`/`${DIIS_ROOT}` 白名单展开、`search_path` 裸命令 `X_OK` 查找、`realpath` 越界拒绝、`/home/<user>` 硬编码告警、拒绝模型缓存落 `/tmp`）。
3. **测试框架**：使用 Node v22.12.0 内置 `node:test`（配合 `node --experimental-strip-types` 运行 TS 测试），测试文件放 `tests/contract/`（`.test.ts` 或 `.mjs`，若用 `.ts` 注意导入显式 `.ts` 扩展名与 `erasableSyntaxOnly`）。`TEST-CON-001` 至 `TEST-CON-008`（P2 门禁；`TEST-CON-009` 属 P8）逐条对应真实测试与 Evidence，故障注入（超时、崩溃、乱序 epoch、重复幂等键、取消后迟到事件、Provider 切换回滚）必须有 PASS/FAIL 原始输出留档。
4. **工具链约束**：保持 Node 原生 type stripping 兼容（不使用 TypeScript `enum`/参数属性等不可擦除语法），`import` 带 `.ts` 后缀；每次提交前跑 `./node_modules/.bin/tsc -p . --noEmit`、契约测试与 `.venv/bin/python scripts/validate.py`。

