# P4 ASR Provider — Deviations And Decisions

> 文档版本 0.6.1 ｜ 状态：已通过（人工批准，2026-12-26） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [偏差与决策](#偏差与决策)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P4 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | OpenHands AI（P4 ASR Provider 实施执行者） |
| 关联任务 | P4.1; P4.2; P4.3; P4.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-ASR-001, TEST-ASR-002, TEST-ASR-003, TEST-ASR-004, TEST-ASR-005, TEST-ASR-006, TEST-ASR-007, TEST-ASR-008, TEST-ASR-009 |
| 相关 Commit | V0–V10 见 [02-IMPLEMENTATION-LOG.md](02-IMPLEMENTATION-LOG.md)；V11（#53）本切片本地 commit |

## 偏差与决策

| ID | 决策/偏差 | 原因 | ADR | 批准人 |
|---|---|---|---|---|
| DEC-P4-001 | ASR 服务目录采用 `native/services/asr/`，同步修正 `docs/16` 布局基线中原写的 `native/models/asr-sherpa/`；V5 复核 `docs/16`、`docs/18` 均已使用该基线 | P1 骨架已建 `native/services/asr/` 与 `native/services/tts-ltvox/`，保留双目录会造成实现位置歧义 | 不新增 ADR（目录对齐，非架构变更） | 项目负责人（2026-12-25 入口裁决） |
| DEC-P4-002 | sherpa 依赖采用「仅补 v1.13.8 官方头文件 + 链接本机 pub-cache 预编译库与随附 ORT」，不做源码重建，不以 Python 绑定作为验收路径 | 改动最小、版本严格对齐，规避 CMake 自动拉静态 ORT 与 GCC 12 ABI 冲突 | [ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md) 决策 4 | 项目负责人（2026-12-25 批准下载头文件） |
| DEC-P4-003 | 语料构成：`zh-base` 用 Common Voice clean；`zh-num`/`zh-mix` 用 LtVox 合成并标注 `synthetic`；`zh-proper` 用已授权 Genshin 真人专有名词 | CV `test.tsv` 无阿拉伯数字与拉丁词，真人来源不可得；合成结果与真人 CER 分表报告 | 不新增 ADR（测试集构成） | 项目负责人（2026-12-25 裁决） |
| DEC-P4-004 | 不下载 14M Zipformer zh 基线权重，报告如实注明未复现 kit ADR-0002 的 13.57%/32.11% | 架构验证不需该权重，且下载须单独报批 | 不新增 ADR | 项目负责人（2026-12-25 裁决） |
| DEC-P4-005 | 第二对比候选选 Paraformer-zh int8（非流式），流式指标如实标 `N/A (non-streaming)` | 本机现成、与 sherpa-onnx 同栈同 ORT，避免新下载与依赖分叉 | 不新增 ADR | 项目负责人（2026-12-25 裁决） |
| DEC-P4-006 | 归一化、CER、首字延迟与首字不劣化口径冻结在 [docs/19](../../docs/19-CHINESE-ASR-TEST-SPEC.md)，不单独立 ADR | 度量口径属可迭代规范，随实测演进；但一旦用于出数须先冻结 | 不新增 ADR | 项目负责人（2026-12-25 同意） |
| DEC-P4-007 | 引擎崩溃重连只作为行为断言补充（EV-ASR-006-RECOVERY），不冒充 `docs/11` Test ID | `docs/11` 没有对应的崩溃恢复 TEST；如实记录能力边界，避免把补充断言算作验收 PASS | 不新增 ADR | 项目负责人（2026-12-25 审查口径） |
| DEC-P4-008 | 构建开关落地为 `DIIS_BUILD_MODEL_SERVICES` 真实子目录构建 + `DIIS_BUILD_SHERPA_ASR` 默认 `OFF`；V1–V6 沙箱把该开关为 `ON` 视为 `FATAL_ERROR`，真引擎编译属 V7（V7 已落地 `SherpaOnlineEngine` 并移除该 `FATAL_ERROR`） | P1 的 `FATAL_ERROR` 占位改为真实构建入口；默认关闭保证沙箱与 CI 零 sherpa 依赖，真引擎只在目标机 V7 显式开启 | [ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md) 决策 4 | 项目负责人（2026-12-25 入口裁决） |
| DEC-P4-009 | 下混 `(L+R)/2` 与 48 kHz→16 kHz 带限 FIR 抽取归 ASR 服务入口，`audio-worker` 与 `voice-runtime` 不做逐帧重采样 | 保持 `audio-worker` 只做设备与时钟、TS 侧不承担信号处理；契约仍是 PCM16K，转换只有一个归属点 | [ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md) 决策 3 | 项目负责人（2026-12-25 入口裁决） |
| DEC-P4-010 | 控制面消息名、必填字段、响应值与状态迁移以 `native/services/asr/` 与 `src/asr/` 实现为准（`asr.opened`/`asr.ring_ok`/`asr.primed`/`asr.claimed`/`asr.accepted`/`asr.finalize_ack`/`asr.released`/`asr.reset_ok`/`asr.closed`/`asr.rejected`） | V1–V3 实现已冻结线上 `type`；文档使用短名会让实现者与测试者各写一套 | 不新增 ADR（文档对齐） | 项目负责人（2026-12-25 V5 口径） |
| DEC-P4-011 | V5 只对齐 V1–V4 沙箱实现；sherpa endpoint 双轨真机断句行为、双轨 `final` 竞争与 E4 数字不在本切片最终对齐（后续由 V7 落地实现与自测，正式 E4 与门禁对齐仍留 V9/V11；V9 已出数，V11 已完成最终对齐） | 沙箱无 sherpa/模型/语料，提前写死真机语义会把 E3 猜测冒充 E4 结论 | 不新增 ADR | 项目负责人（2026-12-25 V5 口径） |
| DEC-P4-012 | V7 自测证据编号取 `EV-ASR-010`；修正 `docs/19` 与设备手册的 V9 证据映射：V9 正式 `TEST-ASR-001/002/003/004/009` 汇总证据用 `EV-ASR-011..015`，四子集分次运行用 `EV-ASR-016..019`，`EV-ASR-003/004` 停用；既有 `EV-ASR-001/002/005..008` 文件名不动（合并 V5 后由 008/009 顺延重编号避免冲突） | `EV-ASR-001/002` 已被 V1/V6 占用、`EV-ASR-005/006` 已被 V2/V3 E3 占用，旧映射（`TEST-ASR-00N`→`EV-ASR-00N` 与四子集 `003..006`）互相冲突；V7 自测无 `docs/11` Test ID 且不产 CER，不能占用正式 TEST 证据号 | 不新增 ADR | 实现代理按如实编号与既有占用事实执行（2026-12-25）；**V11（#53）已复核**：`EV-ASR-001..020` 台账齐全、`EV-ASR-003/004` 停用说明一致，`validate.py` 的 `evidence-references-exist` 通过 |
| DEC-P4-013 | sherpa/ORT 链接采用共享 CMake 模块 `SherpaOnnxPrebuilt.cmake`：`DT_RPATH`（`--disable-new-dtags`）写死 `DIIS_SHERPA_LIB_DIR`（pub-cache 绝对路径），不用 `$ORIGIN` 也不依赖 `LD_LIBRARY_PATH` | 库位于 `~/.pub-cache/...` 而非二进制同级目录，`$ORIGIN` 无法直接指向；`DT_RPATH` 优先级高于 `LD_LIBRARY_PATH`，已用指向系统 ORT 1.21 的 hostile `LD_LIBRARY_PATH` 实测 `/proc/<pid>/maps` 仅映射单一 sherpa 1.13.8 + ORT 1.28.2（EV-ASR-010） | ADR-019 决策 4（细化 RPATH 形式） | 实现代理执行并经实测验证（2026-12-25） |
| DEC-P4-014 | V8（#50）四子集清单与音频落盘：`zh-base` 200 条 Common Voice zh-CN clean（seed 20261225，165 说话人，≥10）、`zh-num` 50 与 `zh-mix` 50 由 LtVox 上游 `chain_host` 二进制直接合成（style 2、3 音色轮换、固定脚本，标注 `synthetic`）、`zh-proper` 50 条已授权 Genshin 真人专有名词（剔除 `带变量语音 - Placeholder` 与 `{NICKNAME}`/`#` 占位符）；**合成语料不经 P5 TTS 适配层**，仅四份清单入库，音频落盘目标机 `~/chotu_eval/diis_asr_corpus/` 不入库不上云 | 绕开 P5 避免 P4 被 P5 阻塞；CV `test.tsv` 无阿拉伯数字与拉丁词，真人来源不可得（`zh-num`/`zh-mix` 只能合成）；Genshin 语料仅本机非商业研究授权（RK-19）；许可证边界：CV CC0-1.0、LtVox 上游 Apache-2.0（权重含 AISHELL-3 CC BY-NC-ND 4.0 使全项目限非商业研究，ADR-010）、Genshin 仅本机非商业研究评测禁分发；`audio_ref` 用 `cv:` 与相对 `wav_root` 引用，不含硬编码用户名路径（ADR-016） | DEC-P4-003 / DEC-P4-005 / ADR-010 / ADR-016 | 实现代理按冻结口径与用户授权执行（2026-12-25）；**V11（#53）已复核**：四份清单 Schema 校验通过、`audio_ref` 无硬编码用户路径（ADR-016）、合成来源与真人来源在报告分表披露 |
| DEC-P4-015 | V9（#51）`TEST-ASR-004` 原 `docs/19` 冻结字面口径（有 prime 首字保留率 ≥95%）实测 0.600 判 **FAIL**，不伪造 PASS、不放宽阈值、不换更易子集凑数；**项目负责人 2026-12-25 采纳推荐口径**：将口径修订为「有 prime 相对无 prime 基线不劣化（首字帧经 `replay_pre_roll()` 完整回放、两遍 final/partial 一致、delta ≥0）」，并单独报告 vs 参考首字符的模型首字准确率（不设 ≥95% PASS 线）；按修订口径 `TEST-ASR-004` 改判 **PASS**（实测 delta=0.000、30/30 final 一致） | 实测有 prime 与无 prime 30/30 final 与 partial 数完全一致（delta=0.000），证明 prime 缓冲未丢失首字帧；0.600 来自模型对 CV 难句首字的同音字识别误差（战/占、台/他、次/四、夷/咦、尾/为），与 `zh-base` CER 0.21017 数量级一致；字面 95% 实测不可达且该阈值与 prime 机制可靠性无关 | 不新增 ADR（口径修订须项目负责人签字） | **项目负责人已裁决（2026-12-25）：采纳推荐口径；`docs/19` 已拆分为「首字不劣化（通过条件，`first_char_no_regression()`）」与「模型首字准确率（观察项，`first_char_retention()`）」；`TEST-ASR-004` 改判 PASS，#51 可关闭；V11（#53）已复核，原字面口径 0.600<0.950 的 FAIL 事实与根因留痕保留** |
| DEC-P4-016 | V10（#52）第二候选 Paraformer-zh int8 权重许可证核验为 **Apache License 2.0**（ModelScope 模型 API `License` 字段，2026-12-25 查询 `iic/speech_paraformer-large_asr_nat-zh-cn-16k-common-vocab8404-pytorch` 返回；本机 `funasr-paraformer-zh/int8` 词表 8,404 条与 `vocab8404` 一致，但本地导出包未留上游 commit）；记录 `model.int8.onnx`/`tokens.txt` SHA-256；项目整体仍受 ADR-010 非商业研究边界约束，不因引入 Apache-2.0 权重放宽 | P0 依赖报告要求「若将 Paraformer 选入正式验收候选须先读模型卡许可证并记入 P4 决策」，本切片只作第二候选对比、非正式验收主链路，仍按该要求核验留痕 | 不新增 ADR（许可核验留痕；与 ADR-010 边界一致） | 实现代理核验记录（2026-12-25）；V11（#53）已复核，Apache-2.0 记录与 ADR-010 非商业边界披露一致 |
| DEC-P4-017 | V10（#52）同集对比发现两处**计分口径交互**（诊断观察，不替代冻结口径数字、不改 V9/V10 已出数字）：① `zh-num` 的 `digits="hanzi"` 对小数/百分号/前导零/带字母数字表达不等价（`2.5`→`二十五`、`17.5%`→`一百七十五`、`001`→`一`），5 条受影响（`zh-num-014/032/038/047/049`，N=56，CER 0.375；其余 45 条 CER 0.00832）；② `zh-mix` 识别结果把英文逐字母输出为 `j s o n` 形式，`units()` 仍按空格切词产生 insertions，6 条受影响（折叠后诊断 CER 0.12576） | 两者均为度量规则与模型输出格式的交互，非模型数字/英文能力结论；冻结口径下按全量数字如实报告（`zh-num` 0.04655、`zh-mix` 0.21298），不按子集剔除、不粉饰 | 不新增 ADR（口径修订须项目负责人签字） | 实现代理记录（2026-12-25）；V11（#53）已复核：维持诊断观察、不更改冻结口径数字（`zh-num` 0.13035/0.04655、`zh-mix` 0.33671/0.21298），是否修订归一化规则留项目负责人另行决定并记 DEC |
