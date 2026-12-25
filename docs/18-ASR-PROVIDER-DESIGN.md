# ASR Provider 设计

> 文档版本 0.6.5 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [进程与拓扑](#进程与拓扑) · [控制面协议](#控制面协议) · [数据面与格式转换](#数据面与格式转换) · [引擎接缝](#引擎接缝) · [会话层状态机映射](#会话层状态机映射) · [事件映射与身份](#事件映射与身份) · [能力声明口径](#能力声明口径) · [错误、超时与恢复](#错误超时与恢复) · [诊断指标](#诊断指标) · [资源与配置](#资源与配置) · [与后续阶段的衔接](#与后续阶段的衔接)

## 范围

本文定义 P4 的 ASR 服务进程边界、IPC 契约、引擎接缝与能力声明口径，是实现与验收的依据。设计裁决见 [ADR-019](../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md)；对外类型契约仍以 P2 冻结的 [schemas/diis-v0.3.schema.ts](../schemas/diis-v0.3.schema.ts) 与 `provider-events.schema.json` 为唯一权威，本文不新增公开类型。

P4-V1（#45）已落地 `diis-asr-service`（`FakeAsrEngine`）、重采样器、native demo 与 `src/asr/` 客户端；P4-V2（#46）补齐 `prime` 2 s 预滚、claim 归属、`release`/`reset`/`close` 幂等、旧 epoch/generation 入口拒绝、背压与 ring 溢出不连续传播；P4-V3（#47）补齐 `finalize` 3 s 超时兜底（`TEST-ASR-006`）与引擎崩溃后的单次退避重连/预滚恢复。P4-V5（#49）把本文的控制面消息表、字段、状态迁移、事件字段与能力表逐项对齐到 V1–V4 沙箱实现；P4-V6（#44）在目标机补齐 sherpa 1.13.8 头文件并独立自检（E4 `EV-ASR-002`）；P4-V7（#48）将 `SherpaOnlineEngine` 接入 `diis-asr-service` 并落地 endpoint/finalize 双轨自测（E4 `EV-ASR-010`，`src/asr/` 与公开 Schema 零改动）。

沙箱只产 E3；V7 给出的是 #48 切片自测（E4 `EV-ASR-010`）而非四子集 CER；V8/V9 已产出四子集 E4 实测（`EV-ASR-011..019`，`TEST-ASR-001/002/003/004/009` PASS；`TEST-ASR-004` 按 DEC-P4-015 修订口径「首字不劣化」判 PASS，原字面口径 0.600<0.950 的 FAIL 留痕）；V10 产出第二候选同集对比（`EV-ASR-020`，Paraformer-zh int8 非流式，流式指标不适用、不改本文冻结的流式服务契约与 `IAsrEngine` 接缝）。P4-V11（#53）完成最终文档对齐：本文的设计语义与 V1–V10 实现/实测逐项一致（含 endpoint/finalize 双轨终态唯一与 3 s 超时兜底）；P4 门禁已于 2026-12-26 人工签字通过。

## 进程与拓扑

```mermaid
flowchart LR
  subgraph VR["voice-runtime (TS)"]
    ASRC["src/asr/ AsrProvider 客户端"]
    REG["Provider Registry"]
  end
  subgraph AW["audio-worker (C++20)"]
    CAP["PipeWire 采集 48k/2ch"]
  end
  subgraph AS["diis-asr-service (C++20)"]
    SESS["ASR 会话层"]
    ENG["IAsrEngine"]
    SH["SherpaOnlineEngine (目标机)"]
    FK["FakeAsrEngine (CI)"]
  end
  CAP -->|"memfd ring 48k/2ch S16LE"| VR
  ASRC <-->|"UDS 0700 控制面 JSON"| SESS
  ASRC -->|"memfd ring 48k/2ch"| SESS
  SESS --> ENG
  ENG -.-> SH
  ENG -.-> FK
```

- `audio-worker` 对 ASR 完全无感知，只产出 48 kHz 帧；`voice-runtime` 持有 ASR 连接（ADR-019 决策 2）。
- ASR 服务是独立 OS 进程，崩溃或重启不影响音频链路；`src/asr/` 客户端负责退避重连一次，用预滚缓冲 `prime`、重新 `claim` 并重放该 utterance 已推帧（P4-V3）。
- UDS socket 权限 `0700`；父目录必须同为 `0700`。服务启动时 `stat` 校验父目录，不满足即拒绝启动，避免 socket 落在他人可遍历目录。
- `src/asr/index.ts` 导出 `registerAsrServiceProvider(registry, options)`，生产 composition root 用它把真实 provider 注册进 Registry；测试与生产共用同一条注册路径。

## 控制面协议

复用 P3 冻结的帧格式：4 字节大端长度 + UTF-8 JSON（上限 1 MiB），`protocol_version="0.3"`、`schema_revision=1`。连接先交换一次握手，随后逐条请求/响应；所有响应在请求携带 `request_id` 时原样回显 `request_id`，下表不重复列出。

| 握手 | 字段 | 响应 |
|---|---|---|
| 客户端 → 服务 `hello` | `protocol_version`（精确 `"0.3"`）、`schema_revision`（正整数）、`role` | — |
| 服务 → 客户端 `hello_ack` | — | `{protocol_version, schema_revision, accepted, reason?}`；`accepted=false` 后服务关闭连接 |

请求 → 响应（消息名即线上 `type`）：

| 请求 `type` | 必填字段 | 可选字段（缺省） | 成功响应 `type` 与字段 | 失败响应 |
|---|---|---|---|---|
| `asr.open` | `session_id`、`epoch` | `language`（接受但当前不参与引擎配置） | `asr.opened {session_id, epoch}` | `asr.rejected {code:"INVALID_ARGUMENT"}`（非 IDLE） |
| `asr.ring` | — | `capacity`（512）、`ring_bytes`（0）、`source_id`（`""`）、`generation`（0）、`sample_rate`（48000）、`channels`（2）、`has_fd`（false） | `asr.ring_ok {ring_bytes, capacity, ring_pid, ring_fd, source_id, generation, sample_rate, channels, ctrl_size, slot_bytes, seq_offset, h_generation, h_sequence, h_start_sample, h_end_sample, h_monotonic_timestamp_ns, h_sample_rate, h_channels, h_format, h_discontinuity, h_payload_bytes, p_payload, ctrl_write_pos, ctrl_read_pos, ctrl_dropped}`；`has_fd=true` 时 `ring_pid`/`ring_fd` 为 0 | `asr.rejected {code:"INVALID_ARGUMENT"}`（`capacity` 非 2 的幂或 >65536、`ring_bytes` 与布局不符、`has_fd=true` 但缺少 `SCM_RIGHTS` fd、ring 已附着、不支持的采样率/声道） |
| `asr.prime` | — | `frames`（0）、`start_sample`/`end_sample`（缺省不校验窗口） | `asr.primed {status:"primed"\|"ignored", frames, retained, state}`；`retained` 为当前预滚帧数，非 IDLE/PRIMED 时 `status:"ignored"` | `asr.rejected {code:"INVALID_ARGUMENT"}`（未 `asr.ring`、`frames` 超过 ring 持有量或 >1000、首/末帧窗口不匹配） |
| `asr.claim` | `utterance_id` | — | `asr.claimed {utterance_id}` | `asr.rejected {code:"INVALID_ARGUMENT"}`（非 IDLE/PRIMED、未 `asr.ring`） |
| `asr.push` | `sequence`、`start_sample`、`end_sample`、`generation`、`byte_length`（>0） | `epoch`（缺省不校验；存在则必须等于 `asr.open` 的 `epoch`）、`monotonic_timestamp_ns`（0）、`discontinuity`（false）、`backpressure`（false） | `asr.accepted {}`；PRIMED 下只入预滚，CLAIMED 下入引擎 | `asr.rejected {code:"STALE_EPOCH"}`（旧 `epoch` 或旧 `generation`）；`asr.rejected {code:"INVALID_ARGUMENT"}`（状态不允许、字段非法、控制元数据与 ring 帧不符） |
| `asr.finalize` | `utterance_id` | `timeout_ms`（3000；超过 60000 按 60000 处理） | `asr.finalize_ack {status:"final"}`（已产出 final）或 `asr.finalize_ack {status:"pending"}`（等待 `timeout_ms` 后走超时路径） | `asr.rejected {code:"INVALID_ARGUMENT"}`（未处于 CLAIMED 或 `utterance_id` 不匹配） |
| `asr.release` | `utterance_id` | — | `asr.released {utterance_id, released, state}`；不匹配时 `released:false` 且计数 `ignored_events` | 无 |
| `asr.reset` | — | — | `asr.reset_ok {state:"IDLE"}`，从任意非 CLOSED 状态清空文本/预滚/ring 残留 | 无 |
| `asr.stats` | — | — | `asr.stats {partial_count, final_count, error_count, finalize_timeout_count, rejected_stale_frames, rejected_stale_epochs, ring_overflows, backpressure_count, discontinuity_count, engine_restarts, resample_ratio, ignored_events, prime_frames, state}` | 无 |
| `asr.close` | — | — | `asr.closed {}`，随后服务端关闭连接 | 无 |

- 所有失败共用同一错误信封 `asr.rejected {code, message}`；`code` 取 `INVALID_ARGUMENT`、`STALE_EPOCH`、`UNSUPPORTED`。缺少必填字段、字段类型/取值非法、未知请求 `type`（`UNSUPPORTED`）均按此返回；JSON 解析失败返回无 `request_id` 的 `asr.rejected {code:"INVALID_ARGUMENT"}`。
- `asr.push` 的 `sequence`/`start_sample`/`end_sample`/`generation`/`byte_length` 必须与 ring 槽位中的帧头一致，否则拒绝并计入 `rejected_stale_frames`；PCM 字节永不进入这些帧（核心不变量 1）。

服务端事件经同一 socket 异步下发：`asr.partial`、`asr.final`、`asr.error`，字段见「事件映射与身份」。

## 数据面与格式转换

- 采集帧为 S16LE / 2ch / 48 kHz / 10 ms（480 帧采样/通道），与 `core/constants.h` 的帧几何一致。
- 服务入口做**下混 + 重采样**：`(L+R)/2` → 单声道 → 16 kHz（48/16 = 3，整数倍抽取，用带限 FIR 抗混叠），对外呈现为 `AudioFrame` 的 PCM16K 契约。16 kHz 单声道输入按 1:1 直通，便于契约测试复用同一客户端。
- 契约字段 `start_sample`/`end_sample` 以 **16 kHz 采样数**表达，与 `SampleRange` 一致；48 kHz 输入元数据仅用于诊断对齐，不写入事件。
- TS 客户端默认按 PCM16K 打开 ring；需要推送 48 kHz 采集帧时显式传 `input`，服务按每个 `FrameHeader` 的实际格式重新配置重采样器。
- `generation: 0` 表示由首帧锁定 generation，之后不同的 generation 一律拒绝并计入 `rejected_stale_frames`；`asr.push` 携带的 `epoch` 与 `asr.open` 不一致时在服务入口拒绝并计入 `rejected_stale_epochs`，事件在客户端侧再按 epoch fencing 二次隔离。
- ring 溢出策略沿用 P3：客户端丢最旧、置 `discontinuity` 并返回 `backpressure`；服务侧按 `dropped` 增量、header/control `discontinuity` 或 sequence 缺口检测，在缺口后的下一个 partial/final 上置 `discontinuity=true`。公开 `AsrEvent` 是 P1 冻结类型、没有该字段，因此缺口同时由 `range` 的采样跳变与 `discontinuity_count` 诊断暴露，不修改公开契约。
- ring 的所有权有两种合法路径：native 客户端创建 memfd 并用 `SCM_RIGHTS` 随 `asr.ring` 传给服务；Node 无法发送/接收 `SCM_RIGHTS`，因此在父子进程拓扑下由服务创建 memfd，`asr.ring_ok` 返回 `ring_pid`/`ring_fd` 与完整字节布局，客户端经 `/proc/<pid>/fd/<fd>` 附着同一 memfd 后写入。两条路径使用同一 `FrameRing` 布局与同一 `asr.push` 元数据，PCM 均不进入 JSON。

## 引擎接缝

```cpp
class IAsrEngine {
 public:
  virtual ~IAsrEngine() = default;
  virtual bool init(const EngineConfig&) = 0;      // 沙箱：partial 间隔/故障注入；V7 扩展模型路径、线程数、语言
  virtual void accept(const int16_t* pcm, size_t samples, bool endpoint_hint) = 0;
  virtual std::vector<Hypothesis> take() = 0;      // partial / final / endpoint
  virtual void reset() = 0;
  virtual EngineStats stats() const = 0;
  virtual std::string last_error() const { return std::string{}; }
};
```

- `SherpaOnlineEngine`（P4-V7 已实现）：封装 sherpa-onnx C API `OnlineRecognizer`（流式 Zipformer，`bilingual-zh-en-int8`，greedy_search，16 kHz mono PCM16 转 float 喂入），仅在 `DIIS_BUILD_SHERPA_ASR=ON` 时编译；`DIIS_BUILD_SHERPA_ASR=OFF` 时完全不编译 `sherpa_engine.cpp`，CI 零 sherpa 依赖。服务以 `--engine sherpa --model-dir DIR [--num-threads N]`（默认 `num_threads=2`，合法区间 1–64）启动；endpoint 阈值默认 rule1=2.4 s、rule2=1.2 s、rule3=20 s，可用 `--rule1-trailing-silence` / `--rule2-trailing-silence` / `--rule3-utterance-length` 或 `--disable-endpoint` 配置。`finalize` 对应 `endpoint_hint=true`：调用 `SherpaOnnxOnlineStreamInputFinished` 并 flush 解码后产出 `Hypothesis::Kind::Final`（经会话层映射为 `asr.final`）。endpoint 规则命中后调用 `SherpaOnnxOnlineStreamReset` 开启干净流段并同步清零 `segment_final_emitted_`，保证预滚触发 endpoint 后下一 utterance segment 仍能产出 final。
- `FakeAsrEngine`：确定性假引擎（`--engine fake`，默认），供 CI 与沙箱运行会话层测试；`--no-final` 注入「永不产出 final」以验证 `finalize` 超时，`--crash-on-first-accept` / `--crash-on-finalize` / `--crash-after-accepts N` 注入进程级崩溃以验证客户端重连。故障注入仅用于 CI，不进入目标机路径。
- 引擎不得自行产出 `epoch` 或 `utterance_id`，这些由会话层注入（见下节）。

## 会话层状态机映射

严格实现 [docs/05](05-STATE-MACHINES.md) 的 ASR Session；下表按服务端实现列出实际可达迁移。`open` 只在 IDLE 接受（同一连接上重复 `open` 也仅在 IDLE 被接受并重置会话）。

| 状态 | 允许的请求/事件 → 结果 |
|---|---|
| IDLE | `open`→IDLE（重置会话）；`prime`→PRIMED；`claim`→CLAIMED；`push`→消费该 ring 帧并拒绝（计 `ignored_events`）；`reset`→IDLE；`close`→CLOSED |
| PRIMED | `prime`→PRIMED（清空并重新武装预滚）；`claim`→CLAIMED（回灌预滚）；`push`→只入预滚；`reset`→IDLE；`close`→CLOSED |
| CLAIMED | `push`→识别，引擎 endpoint 产出 `final` 时→IDLE；`finalize`→FINALIZING；`release`→IDLE；`reset`→IDLE；`close`→CLOSED |
| FINALIZING | `final`→IDLE；`timeout_ms` 到期→IDLE 并产出 `asr.error{error_code:"TIMEOUT"}`；`reset`→IDLE；`close`→CLOSED |
| CLOSED | 无；连接在 `asr.closed` 后关闭 |

未列出的组合一律忽略：`prime`、状态不允许的 `push`、非匹配 `release`、非匹配 `finalize` 计入 `ignored_events`（依次返回 `status:"ignored"`、`asr.rejected`、`released:false`、`asr.rejected`）；`claim` 在 CLAIMED/FINALIZING 直接返回 `asr.rejected INVALID_ARGUMENT` 且不计数。`cancel` 是客户端本地语义（不存在 `asr.cancel` 控制消息）：客户端立即丢弃未消费事件并关闭连接。

P4-V2 实现 `PRIMED`：`prime` 清空并重新武装 2 s 预滚窗口（至多 200 帧；保留多于 1 帧时 16 kHz 采样数 ≤32000），PRIMED 下的 `push` 只入缓冲、不产出事件；`claim` 把预滚回灌引擎（预滚阶段的 partial 丢弃，仅作上下文）并从预滚首帧建立 `range`。CLAIMED 下的正常路径由引擎 endpoint 直接产出 `final` 并回到 IDLE；`finalize` 是强制路径。`release` 仅释放匹配的 CLAIMED utterance，之后该 utterance 不再产出事件；`reset` 从任意非 CLOSED 状态清空文本、预滚与 ring 残留；`close`/`cancel` 幂等且返回后零事件。真机首字不劣化（`TEST-ASR-004` 通过条件，DEC-P4-015 修订口径）与模型首字准确率（观察项，不设通过线）由 `TEST-ASR-004` 在 E4 判定与单报。

## 事件映射与身份

服务端异步下发三类事件；线上字段是扁平的，`range` 由客户端组装：

| 服务事件 `type` | 线上字段 | 映射到 `AsrEvent` |
|---|---|---|
| `asr.partial` | `utterance_id`、`revision`、`text`、`source_id`、`generation`、`start_sample`、`end_sample`、`discontinuity`、`epoch` | `{type:"partial", utterance_id, revision, text, range{source_id,generation,start_sample,end_sample}, epoch}` |
| `asr.final` | 同上 | `{type:"final", ...}`，`revision` 为该 utterance 的最终值（引擎 endpoint final 或服务端 `finalize` final 共用） |
| `asr.error` | `error_code`、`error_message`、`retryable`、`utterance_id`、`epoch` | `{type:"error", error{code,message,retryable,provider_id}, epoch}` |

- `revision` 在该 utterance 内从 1 开始逐 partial/final 递增；`start_sample`/`end_sample` 以 16 kHz 采样数表达，`SampleRange` 只在客户端组装。
- `discontinuity` 只在服务端检测到缺口后的下一个 partial/final 上为 `true`；公开 `AsrEvent` 是 P1 冻结类型、没有该字段，客户端把缺口折算进 `range` 跳变与 `discontinuity_count`。
- 终态双轨与唯一性（P4-V7 落地，ADR-019 决策 5）：正常路径由 `SherpaOnlineEngine` endpoint 规则命中产出 `final` 并回 `IDLE`，`AsrSession` 记录 `finalized_utterance_id_`，引擎侧 `Reset` 流段状态；随后迟到的同 `utterance_id` `finalize` 幂等返回 `finalize_ack {status:"final"}`，不再触发引擎也不再发事件。若 `finalize` 先进入 `FINALIZING` 则由 `finalize` 路径产出唯一 `final` 或超时 `TIMEOUT` error。每个进入终态的 utterance 终态事件（`final` 或 `error`）恰好一个，二者不并存（ADR-019 决策 5）；`release` 是显式放弃，不产出 terminal。
- 旧 `epoch` 事件在客户端侧按 `epoch` fencing 丢弃并计数，与 P3 代次隔离同构。

## 能力声明口径

`ProviderCapabilities` 如实填写，Registry 只认 `yes`。实现返回 `provider_id="asr-local"`（可由 `AsrServiceProviderOptions.providerId` 覆盖）、`kind="asr"`、`protocol_version="0.3"`，其余字段如下：

| 字段 | 取值 | 依据 |
|---|---|---|
| `location` | `local` | 模型在本机进程内推理，音频不出机 |
| `streaming` | `yes` | 10 ms 帧实时喂入并产出 partial（`TEST-ASR-003`） |
| `partial_results` | `yes` | 引擎 streaming 解码产出 partial（`TEST-ASR-001`） |
| `timestamps` | `yes` | `SampleRange` 由会话层维护 |
| `revision` | `yes` | partial revision 单调 |
| `cancellation` | `yes` | `close`/`cancel` 后零后续事件 |
| `session_resume` | `no` | P4 不实现跨进程断点续识别；重连靠 V2 的 `prime` 预滚 |
| `tool_calling` / `barge_in_signal` / `text_audio_alignment` | `no` | ASR 不适用 |
| `languages` | `["zh-CN","en"]` | 本地 `bilingual-zh-en-int8` 权重语言覆盖 |
| `input_formats` | PCM16K、48 kHz/2ch S16LE | 契约输入为 PCM16K；48 kHz 采集帧在服务入口归一化 |
| `output_formats` | 空 | ASR 不产出音频 |
| `max_session_seconds` | `null` | 未声明上限，由客户端会话生命周期管理 |
| `context_limit_tokens` | `null` | ASR 不使用 token 上下文 |
| `resource_profile` | `expected_rss_mb: null`、`needs_gpu: false`、`needs_network: false` | PSS 由 P4 实测后填入报告（2 线程稳态 ≈113.4 MiB，`EV-ASR-010`），能力声明不预先虚报、保持 `null` |

## 错误、超时与恢复

- `finalize` 超时 3 s（`TEST-ASR-006`，容差 ±0.5 s）：丢弃该 utterance、重置引擎并产出 `asr.error {error_code:"TIMEOUT", retryable:true}`、要求复述；不产生迟到 `final`。每个进入 `finalize` 的 utterance 恰有一个 `final` 或一个 `error`，二者不并存、不缺失；`release` 是显式放弃，不产出 terminal。
- `asr.finalize` 的 `timeout_ms` 缺省 3000，服务端超过 60000 按 60000 处理；超时由连接循环在到期时触发 `abort_finalize`，服务不阻塞在 `finalize` 请求内。
- 背压：数据面 ring 满时客户端丢最旧帧、置 `discontinuity`、`push` 返回 `backpressure` 并在下一次 `asr.push` 报告给服务；服务计入 `backpressure_count`，不阻塞采集线程。非 `PRIMED`/`CLAIMED` 状态的 `asr.push` 被忽略并消费该帧，避免残留帧进入下一 utterance。
- 引擎崩溃：服务进程退出后，客户端等待 100 ms 退避，调用可选 `restart` 监督钩子（未提供则直接重连同一 socket），重连一次并重新 `asr.open`/`asr.ring`；若崩溃前已 `claim`，用客户端保留的预滚窗口重新 `prime`、重新 `claim`，并重放该 utterance 已推送的最近 200 帧，随后可继续 `finalize`。若崩溃发生在 `finalize` 进行中，正在等待的 `finalize` 会先等待恢复完成，再在新连接上重发一次 `asr.finalize`，因此调用方不会永久挂起。重连失败即进入失败态，向 `events()` 下发 `UNAVAILABLE`（`retryable:false`）并关闭队列，不无限重试。该行为无 `docs/11` Test ID，证据标为「行为断言补充」，不冒充任何 TEST 通过。
- `close`/`cancel` 幂等：返回后不得再产出任何事件。`asr.close` 清空服务端尚未下发的内部事件、回 `asr.closed` 并关闭连接；`cancel` 是客户端本地语义（不存在 `asr.cancel` 控制消息），立即丢弃未消费事件并关闭连接。

## 诊断指标

`asr.stats` 的响应 `type` 也是 `asr.stats`，返回：`partial_count`、`final_count`、`error_count`、`finalize_timeout_count`、`rejected_stale_frames`、`rejected_stale_epochs`、`ring_overflows`、`backpressure_count`、`discontinuity_count`、`resample_ratio`、`engine_restarts`、`ignored_events`、`prime_frames`、`state`；`prime_frames` 为当前预滚帧数，`state` 为 `IDLE`/`PRIMED`/`CLAIMED`/`FINALIZING`/`CLOSED`。E4 证据原样收录这些计数，不修饰。

客户端侧诊断：`stale_epoch_count`、`rejected_push_count`、`discontinuity_count`、`unknown_event_type_count`、`reconnect_count`；未知事件类型按 [docs/17](17-COMPATIBILITY-POLICY.md) 忽略并计数。`reconnect_count` 记录客户端成功恢复次数；服务进程内没有引擎重启路径，因此 `asr.stats.engine_restarts` 在 P4-V3 保持 0，进程级恢复以客户端计数为准。

## 资源与配置

- 模型目录、线程数、语言由配置引用，路径经 P2 路径解析器（相对路径、`~`、`${HOME}`、`${DIIS_ROOT}`）解析；禁硬编码 `/home/<用户名>`（[docs/17](17-COMPATIBILITY-POLICY.md)）。`FakeAsrEngine` 不读取模型目录，`SherpaOnlineEngine` 使用 `EngineConfig.model_dir` 与 `num_threads`。
- 模型与依赖只放持久盘，禁 `/tmp`（引擎 `init` 与服务启动均拒绝 `/tmp` 下的模型路径）；sherpa 与 ORT 固定单一组合（DEC-P4-013）：`SherpaOnnxPrebuilt.cmake` 用 `-Wl,--disable-new-dtags` 写入指向 `DIIS_SHERPA_LIB_DIR` 的 `DT_RPATH`（默认 `${HOME}/.pub-cache/hosted/pub.dev/sherpa_onnx_linux-1.13.8/linux/x64`，可在持久盘内改指），`DT_RPATH` 优先于 `LD_LIBRARY_PATH`，禁混链（已在 `EV-ASR-010` 用 hostile `LD_LIBRARY_PATH` 验证 `/proc/<pid>/maps`）。
- 推理线程数 `num_threads` 默认 2（受 RK-12 内存余量约束），通过服务 `--num-threads N`（1–64）配置；V7 目标机实测 2 线程稳态 PSS ≈ 113.4 MiB（116135 KiB），峰值 RSS HWM ≈ 127.7 MiB，详见 [EV-ASR-010](../evidence/asr/EV-ASR-010.md)。
- ASR 服务 PSS 单独统计，不计入 ADR-006 的 350 MB 口径，但须在 P12 整机观察中如实列出。

## 与后续阶段的衔接

- P6：AEC 与插话门控只消费 `AsrEvent`，不需要知道引擎实现；`Explicit Stop Only` 期间 ASR 仍可运行，但不得触发自动打断。
- P8：编排层通过 `ASRProvider` 打开会话，`prime`/`claim` 由 `AudioSource` 的起声判定驱动。
- P10：切换测试要求两个 ASR 实例（真实 + Mock 或双实例），会话边界以 utterance 为准（`TEST-ASR-009`）。
