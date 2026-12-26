# P5 TTS Provider — Input And Dependencies

> 文档版本 0.4.0 ｜ 状态：已通过（人工批准，2026-12-26） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [输入](#输入) · [入口裁决与授权记录](#入口裁决与授权记录) · [依赖](#依赖) · [Entry Criteria](#entry-criteria) · [审查结果](#审查结果)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P5 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | WorkBuddy AI（P5 规格基线与实施执行者） |
| 关联任务 | P5.1; P5.2; P5.3; P5.4 |
| 关联 ADR | [ADR-011](../../adr/ADR-011-AUDIO-WORKER-LANGUAGE-AND-CHOTU-BOUNDARY.md)、[ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md)、[ADR-020](../../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md)，索引见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-TTS-001, TEST-TTS-002, TEST-TTS-003, TEST-TTS-004, TEST-TTS-005, TEST-TTS-006, TEST-TTS-007 |
| 相关 Commit | N/A（进行中） |

## 输入

| 输入 | 位置 | 版本/状态 |
|---|---|---|
| P2 冻结 TTS 契约 | `schemas/diis-v0.3.schema.ts`（`TTSProvider`/`TTSSession`/`TtsVoice`/`TtsSegment`/`TtsEvent`/`ProviderCapabilities`）、`schemas/provider-events.schema.json`（`tts.audio_ready`） | 已冻结，P5 零改动 |
| P2 正式 Mock | `src/testing/mocks/mock-tts.ts`（已支持延迟/丢块/超时/重复/迟到事件/崩溃故障注入） | 可用；需对齐 `final=false` 不发 `segment_done`（一处语义修正） |
| 状态机与接口规范 | [docs/05](../../docs/05-STATE-MACHINES.md) TTS Generation（IDLE/GENERATING/COMPLETE/CANCELLED/FAILED，首包 3 s、块间 2 s，session 级 cancel 零事件，`-15` 结合取消标志区分）、[docs/03](../../docs/03-DIIS-0.3-INTERFACE-SPECIFICATION.md) TTS 段（进程名 `diis-tts-ltvox-service`） | 已冻结；`docs/05` 补充 `segment_done` 与 `final` 规则说明（不改迁移图） |
| IPC 与 ring 复用件 | `native/common/ipc/`（长度前缀 JSON、handshake、fd_pass、uds）、`native/common/frame_ring/`（`FrameRing`/`FrameHeader`/`audio_frame.h`）、P4 `diis-asr-service` 控制面/ring 模式 | P3/P4 已验证可复用；注意 `FrameRing` 满环为 drop-oldest，播放侧须加背压门控 |
| P3 播放内核 | `native/audio-worker/core/playback_controller.h/.cpp`、`shared_ring.h/.cpp`、`constants.h`（48k/2ch/10 ms、staging 2 s 逻辑基线） | 仅内存 staging 与停止内核；**无 PipeWire 输出流**，P5 须补 `pipewire_playback_sink` |
| LtVox 上游源码与权重 | 本机上游 `ltvox-esp32c3` checkout（本机路径运行时经 `LTVOX_UPSTREAM_DIR` 解析，不入代码硬编码），HEAD `811d669b07eebcf96c9ad2b72fa022823eeef1c5` | 已核实 `LICENSE` Apache-2.0；权重随仓库附带：`models/u16/acoustic.shared`、`01.spk`/`02.spk`/`03.spk`、`vocoder16.bin`、`models/speech16.lex`（P0 已记录 SHA-256，合计权重约 1 MB + 词库约 1.28 MB） |
| sherpa 离线推理库（第二候选评估用） | 本机 pub-cache sherpa_onnx_linux-1.13.8 目录下 `libsherpa-onnx-c-api.so`（含 `OfflineTts` VITS 配置） | 已核实存在且 `c-api.h` 含 `SherpaOnnxOfflineTtsVitsModelConfig` |
| 第二真实候选权重 | `vits-melo-tts-zh_en`（sherpa-onnx 官方发布 `tts-models` 包，MIT） | **已获下载批准**，解压到 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/models/tts/vits-melo-tts-zh_en/`，尚未下载（离线评估阶段下载） |
| ASR 参考 CER 裁判 | P4 已验收 sherpa 主模型 `bilingual-zh-en-int8`（持久盘）与 `scripts/acceptance/asr_normalize.py`/`asr_metrics.py` | P4 已 E4 验收；TTS 参考 CER 仅作相对对比（`docs/21`） |

## 入口裁决与授权记录

| 事项 | 裁决（2026-12-26，`/grill-with-docs` 确认） |
|---|---|
| 分支与排期 | 从已合入 P4 的 `main`（`e1e95e7`）切 `p5/tts-provider`；按用户此前裁决「P5 在 P4 完成后另行开工、不再并行」，当前 P5 单独开工（P4 已签字合入）。分支推远端与 PR 合入须单独批准 |
| 「先出规格并独立门禁签字」含义 | 「独立门禁签字」指 **P5 阶段出口门禁**（`05` APPROVED + Documentation Gate 13 项人工签字），与 P4 独立但二者都签过才开 P6；开工前规格门禁为设计文档（`docs/20`、`docs/21`、`ADR-020`）与 spec issue 经项目负责人确认批准（已于 2026-12-26 完成并发布 spec issue #55） |
| 主候选权重与微调 | LtVox 上游 `811d669` 固定权重，**不微调、不重训、不克隆音色**；Genshin 语料不用于 P5 训练（后续训练另报方案）；`rate` 仅 `1.0`（DEC-P5-001） |
| 进程与桥接边界 | 每 session 独占 `diis-tts-ltvox-service` OS 子进程（`open()` 托管 spawn 与回收）；上游源码不 vendor 进 git，经 `LTVOX_UPSTREAM_DIR` 指定并校验 commit pin，DIIS 自写 CMake 只编上游引擎源 + 自有桥接 TU，不复制 kit、不改上游与 kit 仓库；`DIIS_BUILD_LTVOX_TTS` 默认 OFF |
| 播放通路补齐 | 新增独立 `pipewire_playback_sink`（`PW_DIRECTION_OUTPUT`）与 native 播放驱动；P5 侧 2.0 s 逻辑水位背压（`dropped`=0）、`playback_generation` 过滤做取消/切换，不用不可逆的 `explicit_stop` 做切换（DEC-P5-004 / ADR-020 决策 7） |
| 第二真实候选与 007 口径 | 下载 `vits-melo-tts-zh_en`（约 159.5 MiB，MIT）仅做离线同集音质/RTF/参考 CER/盲听对比收口 OQ-12 TTS 侧，不进实时链路与 007；`TEST-TTS-007` 按 Q18 用**两个独立 OS 进程 LtVox 实例**过 E4（DEC-P5-006） |
| 判据收紧 | 不新增 Test ID：修订 `001`（补 p95 ≤1.0 s Proposed）、`002`（2.0 s 逻辑水位 + `dropped`=0 + 快慢合成区分）、`003`（未提交窗口细化）、`005`（零后续 `TtsEvent` + `-15` 映射），同步 `scripts/_data.py` 与 `docs/11`；`Proposed` 阈值在首轮 smoke 后、正式 E4 跑分前一次性冻结，跑后绝不放宽（DEC-P5-005） |
| 盲听 MOS 目标线 | 主推荐声线/风格清晰可懂度 MOS ≥3.5 为可接受目标线（详见 `docs/21`）；作为音质报告与 OQ-12 裁决指标，不新增 Test ID |
| 工单与 Git 授权 | `/to-spec` 新建 P5 spec issue（关联追踪 issue `#6`）→ `/to-tickets` 单层垂直切片（清单经用户确认后已于 2026-12-26 创建 13 张工单 #56–#68，均为 #55 原生子 issue、原生 blocked-by、`ready-for-agent`）；本地 commit 授权在 `p5/tts-provider` 分支按切片执行；每次 push、开 PR、合并单独请示；`#6` 与 spec issue 均待 P5 门禁签字通过后关闭 |
| 系统配置与外部仓库 | 全程不 sudo、不改系统 PipeWire 配置、不触碰 Source 61 / 他人 null-sink（73）；Chotu kit 与 LtVox 上游目录严格只读（不构建、不写入、不 clean/reset） |

## 依赖

- P3（已通过，2026-12-25 人工签字，`lifecycle/P3/05-PHASE-ACCEPTANCE.md`）。
- P4（已于 2026-12-26 人工签字通过并合入 `main` `e1e95e7`；P5 的参考 CER 裁判 ASR 与 IPC/服务进程模式受益于 P4 产物，但按依赖表 P5 前置仅为 P3）。

## Entry Criteria

- [x] 前置阶段验收记录为通过：P3 已人工签字（2026-12-25）
- [x] 输入可访问且版本已记录：见「输入」表（上游 commit `811d669` 与权重文件已只读核实）
- [x] 所需授权（下载、上传、sudo、系统配置）已获书面批准或确认不需要：MeloTTS 权重下载已批准（见上表）；全程无需 sudo、无需改系统配置、无需上传云端；P5 代码 push 另行请示
- [x] 本阶段设计决策已定稿：[ADR-020](../../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md) Accepted，[docs/20](../../docs/20-TTS-PROVIDER-DESIGN.md) 与 [docs/21](../../docs/21-CHINESE-TTS-QUALITY-SPEC.md) 规格基线已编制

## 审查结果

PASS（2026-12-26：入口技术条件与 ADR 设计裁决审查通过，规格基线已获项目负责人批准并发布为 spec issue #55（标签 `ready-for-agent`），并经 `/to-tickets` 确认创建 13 张垂直切片实施工单 #56–#68（2026-12-26，P5-V1..P5-V13））。
