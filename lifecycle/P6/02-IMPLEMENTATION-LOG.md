# P6 AEC 与 Barge-in — Implementation Log

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [记录](#记录)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | 未指派 |
| 关联任务 | P6.1; P6.2; P6.3; P6.4; P6.5 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | N/A |

## 记录

本阶段实施记录（按切片追加）。

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | P6-V9 zh-barge 语料计划落地（#78）：40 条清单文本（20 真插话 + 10 非语音 + 10 背景人声/电视）、录音脚本（物理 HDA 外放条件/持久盘/断点续录/合成占位 smoke）、checklist/takes JSON Schema 与校验器、python 单测 | `evidence/p6/corpus/zh-barge.json`、`evidence/p6/corpus/zh-barge-{checklist,takes}.schema.json`、`scripts/acceptance/zh_barge_lib.py`、`scripts/acceptance/zh-barge-{record,verify}.py`、`tests/python/test_zh_barge_corpus.py`、`package.json`（`eval:zh-barge:*` 4 入口） | docs/23 §zh-barge（Q2/Q9 冻结）：40 条分布 20/10/10，清单入库无音频，持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge/`，文件名 `<subset>-<NN>-<take>.wav`；实录时间窗待 P6.5 单独确认 | 清单 schema/语义/20-10-10 分布断言 + corpus sha256 复核 + `repo-no-tracked-audio` 全 PASS；`--smoke` 生成 40 条合成占位 WAV 与 takes 清单并验证断点续录（跳过已有、重录缺失），synthetic 清单无 `--allow-synthetic` 被校验器拒绝；未执行物理录音（E4 待 P6.5），不改 docs/22/23 | 本分支提交 |
