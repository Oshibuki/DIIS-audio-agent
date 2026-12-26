# P5 TTS Provider — Phase Plan

> 文档版本 0.4.0 ｜ 状态：已通过（人工批准，2026-12-26） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [目标](#目标) · [非目标](#非目标) · [三泳道执行计划](#三泳道执行计划) · [任务](#任务) · [交付物](#交付物) · [风险](#风险) · [本阶段文档](#本阶段文档)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P5 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | WorkBuddy AI（P5 规格基线与实施执行者，分支 `p5/tts-provider`） |
| 关联任务 | P5.1; P5.2; P5.3; P5.4 |
| 关联 ADR | [ADR-008](../../adr/ADR-008-PROCESS-AND-IPC.md)、[ADR-011](../../adr/ADR-011-AUDIO-WORKER-LANGUAGE-AND-CHOTU-BOUNDARY.md)、[ADR-016](../../adr/ADR-016-AGENT-GATEWAY-ACP-PROFILES.md)、[ADR-020](../../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md)，索引见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-TTS-001, TEST-TTS-002, TEST-TTS-003, TEST-TTS-004, TEST-TTS-005, TEST-TTS-006, TEST-TTS-007 |
| 相关 Commit | V1..V12 集成分支合并链 `3955877`..`fdca642`（逐切片见 [02-IMPLEMENTATION-LOG.md](02-IMPLEMENTATION-LOG.md) 切片索引） |
| 关联 Issue | 规格 issue #55；追踪 issue #6；实施工单 #56–#68（P5-V1..P5-V13，均为 #55 原生子 issue，2026-12-26 创建；P5 门禁签字通过后 #55 与 #6 一并关闭）。#56–#68 全部完成并合入集成分支（合并链 `3955877`..`fdca642`，另经评审修复 A `f33ff45`/B `ec26ddb` 两轴收口）；签字记录见 [05-PHASE-ACCEPTANCE.md](05-PHASE-ACCEPTANCE.md) |

## 目标

流式合成可替换：交付冻结契约兼容的 TTS Provider（`TtsServiceProvider` + 独立 OS 进程 `diis-tts-ltvox-service` + 上游 LtVox pin `811d669` 固定权重），支持 3 固定声线与韵律风格、服务侧流式分块与 16k/24k/48k 格式协商重采样、未提交段 revision 替换与 session 级取消。沙箱/CI 只产 E3，目标机产 E4，二者严格分道；P5 在实测完成后经**独立门禁签字**（`05` APPROVED + Documentation Gate 13 项），与 P4 独立，但 P6 入口要求 P4 与 P5 均签字通过。

## 非目标

- 音色克隆、自定义参考音色、模型微调或重训；Genshin 语料训练（后续可训练 TTS 候选另报训练方案，RK-19）。
- 非 `1.0` 语速调节（`rate` 仅接受 `1.0`，记 DEC-P5-001 偏差）。
- LLM 流式文本自动切句（由后续编排层把句段作为完整 `TtsSegment.text` 喂入）。
- Playback Lease 多源仲裁与 Protected Barge-in 语音插话决策（归 P6/P7）。
- 第二真实 TTS 候选接入实时播放链路或 `TEST-TTS-007`（MeloTTS 仅做离线同集选型评估收口 OQ-12 TTS 侧）。

## 三泳道执行计划

按 P3/P4 已验证的 A/B/C 分离执行，接缝由 [ADR-020](../../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md) 的 `ITtsEngine` 与 `DIIS_BUILD_LTVOX_TTS` 开关隔离：

| 泳道 | 范围 | 工单 | 证据等级 | 状态 |
|---|---|---|---|---|
| A. CI / 可移植内核（无外部权重与声卡） | `diis-tts-ltvox-service` 骨架与 `tts.*` 控制面 + memfd ring 数据面（0700/`SO_PEERCRED`）、`ITtsEngine` + `FakeTtsEngine`、会话队列与状态机（`IDLE`/`GENERATING`/`COMPLETE`/`CANCELLED`/`FAILED`、未提交 revision 窗口、首包 3 s/块间 2 s 超时）、`src/tts/` TS 客户端与 `spawnTtsService`、`mock-tts` `final` 对齐与共用契约测试、播放背压与 generation 过滤纯逻辑单测 | #56–#59、#61（P5-V1..V4、V6） | E3 | 已完成（本地合入 `p5/tts-provider`；#68 全量回归复跑全绿） |
| B. 目标机（上游 LtVox 桥接 + PipeWire 输出 + E4） | DIIS 自写 CMake 编译上游引擎源 + `esp_timer.h` shim + 自有桥接 TU、`LtVoxEngine`（声线表绑定与 `ch8_voice_select`）、服务侧 16k→24k/48k 重采样、`pipewire_playback_sink`（`PW_DIRECTION_OUTPUT`）与 native 播放驱动、`TEST-TTS-001/002/004/006/007` E4 实测、MeloTTS 下载与离线同集评估 + 盲听 MOS（OQ-12 收口） | #60、#62–#67（P5-V5、V7–V12） | E4 | 已完成（001/002/004/006/007 正式 E4 PASS，盲听 MOS 与 OQ-12 TTS 侧结论经 #67 人工收口） |
| C. 文档与门禁 | `ADR-020`、`docs/20` TTS Provider 设计、`docs/21` 中文 TTS 音质评估规范、`docs/05` 段完成事件规则补充、`docs/11` 与 `scripts/_data.py` 判据同步、`lifecycle/P5/00/01/04`、状态镜像同步、OQ-12/RK 更新、测试报告与证据台账回填、Documentation Gate 13 项与人工签字 | 规格基线已编制；门禁收尾见 #68（P5-V13） | Documentation Gate | #68 送签材料产出（finalize/validate TOTAL_FAIL 0、13 项逐项目检见 [05](05-PHASE-ACCEPTANCE.md)）；项目负责人已于 2026-12-26 签字 APPROVED |

说明：规格基线于 2026-12-26 经 `/grill-with-docs` 多轮质询确认；实施工单由 `/to-spec` → `/to-tickets` 单层垂直切片创建为 13 张子 issue（P5-V1..P5-V13 = #56–#68，均为 #55 原生子 issue、原生 blocked-by 依赖边、`ready-for-agent`，清单经项目负责人 2026-12-26 确认），不另建平行双套任务 issue。

## 任务

按 WBS P5.1–P5.4 组织的任务范围（实施工单粒度以 `/to-tickets` 确认的 GitHub Issues 为准）：

- [x] P5.1 TTS 服务进程骨架与独立 IPC：复用 P3 控制面帧与 memfd ring、`0700`/`SO_PEERCRED`、UDS `tts.open`/`ring`/`speak`/`end`/`cancel`/`stats`/`close`（#56）
- [x] P5.1 `ITtsEngine` 接缝、`FakeTtsEngine` 与按触发点命名的故障注入；`TtsServiceProvider`/`spawnTtsService` 子进程托管与 `finally` 清理（#56）；超时看门狗、负码映射与崩溃韧性（#59）
- [x] P5.1 上游 LtVox 只读引用构建（`DIIS_BUILD_LTVOX_TTS` 默认 OFF、`LTVOX_UPSTREAM_DIR` pin `811d669` 校验、DIIS 自有桥接 TU 与 `esp_timer.h` shim、`LtVoxEngine` 声线表与权重加载、缺失拒启）（#60）
- [x] P5.2 流式音频分块与未提交 revision 替换：全量快照、内部 `attempt_id` 过滤、`final` 事件规则、FIFO 单 worker 队列与 `end()` 排空（`TEST-TTS-003` E3）（#57）
- [x] P5.2 服务引擎出口重采样：16k 原生 + 24k/48k 确定性上采样（时长误差 ≤1%，`TEST-TTS-006` E4）与 TS 客户端零信号处理原样转发（#61）
- [x] P5.3 声线配置（`ltvox-01/02/03` + `style` 0–3，`rate` 非 `1.0` 拒 `UNSUPPORTED`，拦截 `[01]` 标签）与 Provider Registry 注册、`capabilities()` 如实声明（#56、#57）
- [x] P5.2/播放驱动 `pipewire_playback_sink`（`PW_DIRECTION_OUTPUT`）与 native 播放驱动：2.0 s 逻辑水位背压（`dropped=0`）、`playback_generation` 过滤、前沿统计（`TEST-TTS-002/004` 支撑）（#62）
- [x] P5.2 session 级 `cancel()` 与 `-15` 取消标志映射（`TEST-TTS-005` E3）、`explicit_stop` 仅终结整个播放会话的边界验证（#58）
- [x] P5.4 目标机 E4 实测：`TEST-TTS-001`（首包 p50/p95 与 p95≤1.0 s 阈值冻结）、`002`、`004`、`006`、`007`（两个独立 OS 进程 LtVox 实例切换）（#63–#65）
- [x] P5.4 音质与选型评估：MeloTTS 下载（已批准）与离线同集评估、参考 CER 与响度归一盲听 MOS（≥3.5 目标线），完成音质与 TTS 性能报告并收口 OQ-12 TTS 侧（#66、#67）
- [x] 门禁收尾：`03/04/05/06` 回填、`docs/11` 与矩阵状态及 Evidence ID 回填（实测前保持 PLANNED）、`docs/13` 台账、状态镜像同步、`finalize.py` + `validate.py`、两轴评审与人工签字（#68 材料产出并送签；2026-12-26 项目负责人签字 APPROVED，见 [05](05-PHASE-ACCEPTANCE.md)）

## 交付物

- [x] TTS Adapter（`src/tts/` TS 客户端 + `native/services/tts-ltvox/` 独立服务进程 `diis-tts-ltvox-service`）
- [x] 流式音频输出（memfd ring PCM + `TtsEvent.audio` 分块流）与未提交 revision/取消状态机
- [x] 音色/声线配置（3 固定声线 `voice_id` + `style` 0–3 配置；语速非默认拒绝说明）
- [x] 格式转换（服务侧 16k/24k/48k mono s16le 重采样）与 E4 播放驱动（含 `pipewire_playback_sink`）
- [x] TTS Test Report（[03-TEST-REPORT.md](03-TEST-REPORT.md) + `evidence/tts/` 记录，证据 ID 实测时分配）
- [x] 音质与首包性能报告（[docs/20](../../docs/20-TTS-PROVIDER-DESIGN.md) 与 [docs/21](../../docs/21-CHINESE-TTS-QUALITY-SPEC.md) 口径，含 MeloTTS 同集对比与 OQ-12 TTS 侧结论）

## 风险

- **RK-04 许可证**：LtVox 权重训练语料含 AISHELL-3（CC BY-NC-ND 4.0），限本机非商业研究，报告头部声明；不复制 kit 无 LICENSE 代码（kit `LICENSE` 缺失见 RK-17）。
- **首包过慢 / 块间超时**：001 首包 p95 ≤1.0 s 与状态机 3 s 硬超时分离；首轮 smoke 校准后冻结阈值，正式跑分后不放宽。
- **RK-13 非重入与 `-15` 歧义**：每 session 独占 OS 进程 + 内部取消标志与 `attempt_id` 过滤；非取消 `-15` 映射 `UNAVAILABLE` 不伪装取消。
- **P3 播放缺口（新识别）**：P3 无 PipeWire 输出消费者、`FrameRing` 满环 drop-oldest（物理 2.56 s 环）、`PlaybackController` 停止不可逆；由 ADR-020 决策 7 与 DEC-P5-004 缓释，须以 E4 验证 `dropped`=0、无锁死、零重叠。
- **RK-12 内存与负载**：单合成线程、模型权重约 2.4 MB 常驻；离线第二候选评估与实时 E4 串行不并发，E4 前确认评估进程退出。
- **诚实证据**：E3 不冒充 E4；`001/002/004/006/007` 正式 PASS 只认目标机实测；盲听 MOS 低分样本不隐去。

## 本阶段文档

[ADR-020](../../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md) TTS 服务进程与播放边界裁决、[docs/20](../../docs/20-TTS-PROVIDER-DESIGN.md) TTS Provider 设计、[docs/21](../../docs/21-CHINESE-TTS-QUALITY-SPEC.md) 中文 TTS 音质评估规范、[03-TEST-REPORT.md](03-TEST-REPORT.md) TTS 测试报告（已回填，含 E3/E4 分道表与 #68 全量回归）、[05-PHASE-ACCEPTANCE.md](05-PHASE-ACCEPTANCE.md) 门禁签字记录（已通过，APPROVED，2026-12-26）。
