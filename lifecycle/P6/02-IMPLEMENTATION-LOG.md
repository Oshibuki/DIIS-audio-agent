# P6 AEC 与 Barge-in — Implementation Log

> 文档版本 0.3.1 ｜ 状态：In Progress ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [记录](#记录)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | AI 实施流水线（P6-V1 起追加） |
| 关联任务 | P6.1; P6.2; P6.3; P6.4; P6.5 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | N/A |

## 记录

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | **P6-V1（#70）门控决策核心与 Fake AEC 适配器**：`AecObservation` C++ 镜像（health/near_end/reference_gap/reverse_generation/near_end_duration_ms）+ 域校验（`reverse_generation>=0`、`near_end_duration_ms>=0`）；`decideBargeIn(obs,ctx)` 纯函数实现冻结 `TurnDecisionProvider` 语义，9 枚举全判决；判决优先级逐字取 docs/22 §门控与状态机判决表（= `src/core/barge-in.ts` fail-closed 顺序）：`NOT_PLAYING > AEC_UNAVAILABLE > AEC_NOT_CONVERGED > REFERENCE_GAP > REVERSE_GENERATION_MISMATCH > NEAR_END_UNKNOWN > NO_NEAR_END > TOO_SHORT > OK`；冻结 `AECProvider` 接缝与 `FakeAecProvider`（pushReference/process/reset + readonly id，可注入 observation、可编程 reset handler）；E3 单测 `diis_aec_tests` 覆盖 TEST-BRG-004/005/006、9 种 reason 全表驱动、playing=false/TOO_SHORT/ADAPTING+DEGRADED/NEAR_END、判决顺序与边界；顺带 DEC-P6-001 根因修复 `diis_tts_tests` park/join 挂死与调度竞态 | `native/audio-worker/core/{aec_observation.h,aec_observation.cpp,aec_decision.h,aec_decision.cpp,aec_provider.h,fake_aec_provider.h,fake_aec_provider.cpp}`、`native/audio-worker/tests/aec_tests.cpp`、`native/audio-worker/CMakeLists.txt`、`native/services/tts-ltvox/{session.cpp,fake_engine.h,fake_engine.cpp,tests/tts_tests.cpp}`、`lifecycle/P6/{02-IMPLEMENTATION-LOG.md,04-DEVIATIONS-AND-DECISIONS.md}` | P6 门控引擎无关核心落地，为 #71 参考 tee、#72/#73 AEC 适配与 #76 状态机接线提供 `AecObservation`/`AECProvider`/`decideBargeIn` 接缝；冻结 schema 与 P3 冻结件零改动；`diis_tts_tests` 48 例连跑 3 次零失败 | TEST-BRG-004/005/006 E3 自动化证据就绪（`diis_aec_tests` 9 例）；`diis_tts_tests` 48 例（含新增 2 例确定性回归）稳定；`npm run check` 与 native ctest 全绿 | 本地提交 `p6/v1`（见汇报 commit range） |
