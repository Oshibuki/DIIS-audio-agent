# ADR-019 P4 ASR 独立服务进程、数据面契约与重采样归属

> 文档版本 0.3.0 ｜ 状态：Accepted ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)

## 状态

Accepted（P4 入口设计评审确认，2026-12-25；随 P4 实现落地）

## 背景

P3 已冻结两进程拓扑与 IPC 口径（[ADR-008](ADR-008-PROCESS-AND-IPC.md)）：`voice-runtime`（TS）与 `audio-worker`（C++20）之间控制面走长度前缀 JSON、数据面走 memfd SPSC ring + `SCM_RIGHTS`，PCM 不进 JSON Event Bus（核心不变量 1）。P3 实现提供了可复用的控制面帧、`FrameRing` 与 UDS `SO_PEERCRED`/0700 权限代码。

P4 需要引入**第三个本地进程**承载 sherpa-onnx 流式推理。`docs/03` 已定「在独立 ASR 模型服务进程中直接对接 sherpa-onnx 流式推理 API，由 `src/asr/` 的 `ASRProvider` 客户端桥接 `AudioFrame` 与 `AsrEvent`」，但未定：PCM 如何跨进程传输、谁持有连接、48 kHz 采集如何变成契约要求的 16 kHz 单声道（`AudioFrame` 为 PCM16K）、以及 `final` 由引擎还是 DIIS 会话层产出。

## 问题

1. ASR 服务的音频入参如何传输，才能不破坏「PCM 不进 JSON」并复用 P3 已验证的实现，而不是新造第三套协议？
2. 谁持有 ASR 连接：`audio-worker` 直连 ASR（少一次搬运，但让音频进程依赖模型服务），还是 `voice-runtime` 持有（多一次搬运，但保持进程职责单一）？
3. 采集是 48 kHz/2ch，`AudioFrame` 契约为 16 kHz/单声道。下混与重采样放在哪一侧，才不把 CPU 与延迟代价藏进错误的位置？
4. `final` 的产出者是谁：sherpa endpoint 规则自动断句，还是 DIIS 会话层显式 `finalize()`？两者语义不同（前者是识别层判断，后者是会话层强制），混用会导致 `TEST-ASR-002`（每 utterance final=1）不可判定。

## 决策

1. **第三个进程 `diis-asr-service`（C++20，`native/services/asr/`）**，与 `voice-runtime` 之间复用 P3 已冻结的控制面帧（4 字节大端长度 + UTF-8 JSON，上限 1 MiB，`protocol_version="0.3"`、`schema_revision=1` 握手）与数据面 memfd SPSC ring + `SCM_RIGHTS`；UDS 权限 0700 + `SO_PEERCRED` 对端校验。PCM 字节永不进入 JSON 帧。
2. **`voice-runtime` 持有 ASR 连接**，`audio-worker` 保持对 ASR 完全无感知：worker 只产出 48 kHz 帧（采集）与消费播放帧，不引入模型服务依赖。ASR 会话归属、`epoch` 门控与 `prime` 预滚缓冲由 `src/asr/` 客户端与会话层掌握。
3. **下混与重采样归属 ASR 服务入口**：服务侧把 48 kHz/2ch S16LE 下混为单声道并重采样到 16 kHz，对外契约仍是 PCM16K。`audio-worker` 不新增第二路输出，`voice-runtime` 不做逐帧重采样。若 P12 实测显示该处 CPU 或延迟成为瓶颈，再评估前移（属可回退的量化决策，记偏差即可）。
4. **`IAsrEngine` 注入接缝**：引擎接口与 sherpa 依赖隔离，`SherpaOnlineEngine` 仅在 `DIIS_BUILD_SHERPA_ASR=ON` 的目标机构建中编译，CI 使用确定性 `FakeAsrEngine`。该开关默认关闭，与 `DIIS_BUILD_PIPEWIRE_BACKEND` 同构，保证沙箱与 CI 零 sherpa 依赖。
5. **`final` 双轨但职责分明**：sherpa endpoint 规则产出 `final` 后会话回 `IDLE`（正常路径）；DIIS 会话层 `finalize(utterance_id)` 为强制路径，超时 3 s 未获 `final` 则丢弃该 utterance、产出 `error` 并要求复述（`docs/05` 既有口径）。任一路径都必须保证每个已 claim 的 utterance 恰好一个 `final` 或一个 `error`。
6. **进程间会话身份**：ASR 服务不持有 `session_id`/`epoch` 权威，仅回显客户端下发的 `epoch`；旧 `epoch` 或旧 `generation` 的帧在服务入口被拒绝，事件在客户端侧再按 `epoch` 二次隔离（与 P3 代次隔离同构）。

## 替代方案

- **`audio-worker` 直连 ASR 服务并转发 16 kHz 帧**：省一次用户态搬运，但让音频进程依赖模型服务生命周期，破坏 P3 已验收的「worker 只做设备与时钟」边界，且 AEC 参考路径（P6）仍需 48 kHz，否决。
- **`voice-runtime` 内嵌 sherpa（Node 原生插件或子进程外挂）**：违反 ADR-011 的进程边界与 `docs/03` 的独立服务进程口径，且 ORT 版本混链风险落在 Node 进程内，否决。
- **TS 侧逐帧重采样**：Node 侧 10 ms 逐帧重采样在 Soak 下有抖动风险，且把信号处理逻辑放到最不该放的一侧，否决（保留为 P12 回退选项）。
- **`final` 只由 DIIS 会话层 `finalize()` 产出**：延迟高（必须等会话层判定静音结束），且浪费 sherpa 自带 endpoint 能力，否决；改为双轨分工。
- **新建第三套 ASR 专用协议（如 gRPC/HTTP）**：引入新依赖与新的权限模型，且与「PCM 不进 JSON、数据面走 memfd」的既有不变量不一致，否决。

## 优点

- 三进程复用同一套 IPC 口径与安全边界，P4 无需重造传输层，`SO_PEERCRED`/0700/`SCM_RIGHTS` 已由 P3 验证。
- `audio-worker` 与 sherpa 解耦：CI 与沙箱可在零模型、零 sherpa 依赖下编译并跑 `TEST-ASR-005..008`。
- 重采样归属服务入口，使「契约是 PCM16K」与「设备是 48 kHz」两个事实都保持诚实，不靠隐藏转换蒙混。
- `final` 双轨分工让正常路径低延迟、异常路径可判定，`TEST-ASR-002` 的「每 utterance final=1」有明确责任人。

## 缺点

- PCM 从 worker 到 ASR 服务多一次进程内拷贝（16 kHz/16 bit ≈ 32 KB/s，可接受），但链路诊断点增加。
- ASR 服务需自行处理下混与重采样，实现量与测试面（重采样正确性）落在 P4。
- endpoint 规则与 `finalize()` 超时并存，需要显式测试二者竞争时（几乎同时触发）不产生双 `final`。

## 接口影响

`schemas/diis-v0.3.schema.ts` 的 `ASRProvider`/`ASRSession`/`AsrEvent` 与 5 个冻结 JSON Schema **零改动**；新增 `native/services/asr/` 下的引擎接缝与 IPC 实现、`src/asr/` 下的客户端与 Registry 条目。ASR 服务诊断指标（`partial_count`、`final_count`、`finalize_timeout_count`、`rejected_stale_frames`、`resample_ratio`）通过控制面 `stats` 响应暴露，不进公开事件类型。

## 迁移策略

P4 一次性落地；P5 TTS 服务按同一模式（独立进程 + 同套控制面帧）复用，不新增协议。若未来换引擎（如流式 Conformer），只需替换 `IAsrEngine` 实现，客户端与 IPC 不变。

## 验收要求

- `TEST-ASR-005/006/007/008` 在 CI（`FakeAsrEngine`）PASS，作为 E3 证据。
- `TEST-ASR-001/002/003/004/009` 在目标设备以 `SherpaOnlineEngine` + 本地权重实测 PASS，标注 E4。
- 旧 `epoch`/旧 `generation` 帧注入下，服务入口拒绝计数 > 0 且客户端侧事件串扰 = 0。
- `finalize` 3 s±0.5 s 超时返回 `error` 且不产生迟到 `final`（`TEST-ASR-006`）。
