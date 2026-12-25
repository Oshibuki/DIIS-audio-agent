# P4 ASR Provider — Input And Dependencies

> 文档版本 0.4.1 ｜ 状态：已通过（人工批准，2026-12-26） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [输入](#输入) · [入口裁决与授权记录](#入口裁决与授权记录) · [依赖](#依赖) · [Entry Criteria](#entry-criteria) · [审查结果](#审查结果)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P4 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | OpenHands AI（P4 ASR Provider 实施执行者） |
| 关联任务 | P4.1; P4.2; P4.3; P4.4 |
| 关联 ADR | [ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md)，索引见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-ASR-001, TEST-ASR-002, TEST-ASR-003, TEST-ASR-004, TEST-ASR-005, TEST-ASR-006, TEST-ASR-007, TEST-ASR-008, TEST-ASR-009 |
| 相关 Commit | V0–V10 见 [02-IMPLEMENTATION-LOG.md](02-IMPLEMENTATION-LOG.md)；V11（#53）本切片本地 commit |

## 输入

| 输入 | 位置 | 版本/状态 |
|---|---|---|
| P2 冻结契约 | `schemas/diis-v0.3.schema.ts`（`ASRProvider`/`ASRSession`/`AsrEvent`/`SampleRange`）、`schemas/provider-events.schema.json` | 已冻结，P4 零改动 |
| P2 正式 Mock | `src/testing/mocks/mock-asr.ts` | 已支持延迟/丢帧/超时/部分结果/迟到事件故障注入 |
| P3 音频内核与 IPC | `native/audio-worker/`（`FrameRing`、控制面帧、UDS `SO_PEERCRED`/0700、memfd `SCM_RIGHTS`）、`scripts/acceptance/` | P3 已签字通过 |
| 状态机口径 | `docs/05` ASR Session（IDLE/PRIMED/CLAIMED/FINALIZING/CLOSED，finalize 3 s 超时，超时丢弃 utterance） | 已冻结 |
| 本机流式权重 | 目标机 `ltvox-personal-voice/tools/asr/models/bilingual-zh-en-int8/`（int8 三件套 + `tokens.txt`，SHA-256 已记录） | P0 盘点齐备 |
| sherpa 运行库 | 目标机 `~/.pub-cache/hosted/pub.dev/sherpa_onnx_linux-1.13.8/linux/x64/`（`libsherpa-onnx-c-api.so`、`libsherpa-onnx-cxx-api.so`、随附 `libonnxruntime.so`） | 齐备；缺头文件（RK-14） |
| 第二对比候选 | 目标机 SenseVoice int8、Paraformer-zh int8、Parakeet 0.6B（均非流式） | 本地已有，无需下载 |
| 中文语料 | Common Voice zh-CN（`zh-base`）、LtVox 合成（`zh-num`/`zh-mix`）、Genshin 中文语料（`zh-proper`，已授权本机非商业评测） | 按下方裁决使用 |

## 入口裁决与授权记录

| 事项 | 裁决（2026-12-25，项目负责人批准） |
|---|---|
| 执行泳道 | 沿用 P3 口径：沙箱完成泳道 A（可移植内核）+ C（文档与门禁）并产出目标机一键运行手册，推送新分支；E4 由项目负责人在目标机拉取该分支执行 |
| RK-14 sherpa 依赖 | 采用**选项 a**：只下载 sherpa-onnx v1.13.8 官方源码包并仅取头文件（Apache-2.0），链接本机 pub-cache 预编译库与随附 ORT；不做源码重建、不以 Python 绑定作为验收路径 |
| 14M 基线权重 | **不下载**；报告如实注明未复现 kit ADR-0002 的 13.57%/32.11% 基线数字 |
| `zh-base` 200 条 | Common Voice zh-CN clean 池筛选，≥10 说话人，仅 JSON 清单入库 |
| `zh-num` 50 / `zh-mix` 50 | **LtVox 合成**，清单与报告显式标注 `synthetic`，与真人 CER 分开报告 |
| `zh-proper` 50 | Genshin 中文语料真人专有名词（已授权本机非商业评测），音频不入 git、不上云 |
| 第二对比候选 | **Paraformer-zh int8**（sherpa-onnx 同栈、中文强）；非流式，故仅比 CER，流式指标如实标 N/A |
| 数据面与重采样 | 采用 [ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md)：独立 ASR 服务进程 + 复用 P3 控制面/数据面；下混与 48k→16k 重采样归属服务入口 |
| `final` 产出 | endpoint 规则产出 `final`（正常路径）+ 会话层 `finalize()` 3 s 超时兜底（异常路径），保证每 utterance 恰好一个 `final` 或一个 `error` |
| 度量口径 | 归一化/CER/首字不劣化口径冻结于 [docs/19](../../docs/19-CHINESE-ASR-TEST-SPEC.md)；`TEST-ASR-004` 首字口径按 DEC-P4-015 修订（2026-12-25 批准，原字面口径 FAIL 留痕） |
| P5 排期 | P5 待 P4 完成后另开会话，不在本阶段并行 |

## 依赖

P3（已通过，2026-12-25 人工签字）。

## Entry Criteria

- [x] 前置阶段验收记录为通过：`lifecycle/P3/05-PHASE-ACCEPTANCE.md` 已人工签字（2026-12-25）
- [x] 输入可访问且版本已记录：见「输入」表
- [x] 所需授权（下载、上传、sudo、系统配置）已获书面批准或确认不需要：见「入口裁决与授权记录」
- [x] 本阶段设计决策已定稿：[ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md) Accepted

## 审查结果

PASS（2026-12-25，入口裁决齐备，泳道 A 可开工；泳道 B 依赖目标机执行）
