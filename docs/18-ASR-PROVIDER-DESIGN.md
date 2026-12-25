# ASR Provider 设计

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [进程与拓扑](#进程与拓扑) · [控制面协议](#控制面协议) · [数据面与格式转换](#数据面与格式转换) · [引擎接缝](#引擎接缝) · [会话层状态机映射](#会话层状态机映射) · [事件映射与身份](#事件映射与身份) · [能力声明口径](#能力声明口径) · [错误、超时与恢复](#错误超时与恢复) · [诊断指标](#诊断指标) · [资源与配置](#资源与配置) · [与后续阶段的衔接](#与后续阶段的衔接)

## 范围

本文定义 P4 的 ASR 服务进程边界、IPC 契约、引擎接缝与能力声明口径，是实现与验收的依据。设计裁决见 [ADR-019](../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md)；对外类型契约仍以 P2 冻结的 [schemas/diis-v0.3.schema.ts](../schemas/diis-v0.3.schema.ts) 与 `provider-events.schema.json` 为唯一权威，本文不新增公开类型。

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
- ASR 服务是独立 OS 进程，崩溃或重启不影响音频链路；`src/asr/` 客户端负责重建会话并用预滚缓冲 `prime`。

## 控制面协议

复用 P3 冻结的帧格式：4 字节大端长度 + UTF-8 JSON（上限 1 MiB），握手 `protocol_version="0.3"`、`schema_revision=1`。消息类型（请求 → 响应）：

| 请求 | 载荷 | 响应 |
|---|---|---|
| `asr.open` | `session_id`、`epoch`、`language`、`engine`、`model_dir` | `session_id`、`epoch`、`caps` |
| `asr.ring` | `fd_index`、`frame_samples`、`ring_bytes`、`source_id`、`generation`（fd 随 `SCM_RIGHTS` 传递） | `ring_ok` |
| `asr.prime` | `frames`、`start_sample`、`end_sample` | `primed` |
| `asr.claim` | `utterance_id` | `claimed` |
| `asr.push` | `sequence`、`start_sample`、`end_sample`、`monotonic_timestamp_ns`、`generation`、`discontinuity`、`byte_length` | `accepted` 或 `backpressure` |
| `asr.finalize` | `utterance_id`、`timeout_ms` | `final` 或 `timeout` |
| `asr.release` | `utterance_id` | `released` |
| `asr.reset` | — | `reset` |
| `asr.close` | — | `closed` |
| `asr.stats` | — | 诊断计数（见「诊断指标」） |

服务端事件经同一 socket 异步下发：`asr.partial`、`asr.final`、`asr.error`。PCM 字节永不进入这些帧（核心不变量 1），`asr.push` 只携带整数元数据与数据面引用。

## 数据面与格式转换

- 采集帧为 S16LE / 2ch / 48 kHz / 10 ms（480 帧采样/通道），与 `core/constants.h` 的帧几何一致。
- 服务入口做**下混 + 重采样**：`(L+R)/2` → 单声道 → 16 kHz（48/16 = 3，整数倍抽取，用带限 FIR 抗混叠），对外呈现为 `AudioFrame` 的 PCM16K 契约。
- 契约字段 `start_sample`/`end_sample` 以 **16 kHz 采样数**表达，与 `SampleRange` 一致；48 kHz 输入元数据仅用于诊断对齐，不写入事件。
- ring 溢出策略沿用 P3：丢最旧并置 `discontinuity`，服务侧在缺口后首帧上传播该标记。

## 引擎接缝

```cpp
class IAsrEngine {
 public:
  virtual ~IAsrEngine() = default;
  virtual bool init(const EngineConfig&) = 0;      // 模型路径、线程数、语言
  virtual void accept(const int16_t* pcm, size_t samples, bool endpoint_hint) = 0;
  virtual std::vector<Hypothesis> take() = 0;      // partial / final / endpoint
  virtual void reset() = 0;
  virtual EngineStats stats() const = 0;
};
```

- `SherpaOnlineEngine`：封装 sherpa-onnx `OnlineRecognizer`（流式 Zipformer），仅在 `DIIS_BUILD_SHERPA_ASR=ON` 时编译。
- `FakeAsrEngine`：确定性假引擎，供 CI 与沙箱运行会话层测试；可注入「永不产出 final」以验证 `finalize` 超时。
- 引擎不得自行产出 `epoch` 或 `utterance_id`，这些由会话层注入（见下节）。

## 会话层状态机映射

严格实现 [docs/05](05-STATE-MACHINES.md) 的 ASR Session：

| 状态 | 进入事件 | 允许离开 |
|---|---|---|
| IDLE | 初始 / `final` 后 / `release` 后 / `reset` 后 | `prime`→PRIMED、`claim`→CLAIMED、`close`→CLOSED |
| PRIMED | `prime` | `claim`→CLAIMED、`reset`→IDLE |
| CLAIMED | `claim` | `finalize`→FINALIZING、`release`→IDLE |
| FINALIZING | `finalize` | `final`→IDLE、超时→IDLE（丢弃 utterance + `error`） |
| CLOSED | `close`/`cancel` | — |

未列出的 (状态, 事件) 组合一律忽略并计数，绝不隐式跳转。`prime` 保留最近 2 s（200 帧 @10 ms）预滚缓冲，用于重连后首字不丢（`TEST-ASR-004`）。

## 事件映射与身份

| 服务事件 | `AsrEvent` | 关键字段 |
|---|---|---|
| `asr.partial` | `{type:"partial"}` | `utterance_id`、`revision` 单调递增、`text`、`range{source_id,generation,start_sample,end_sample}`、`epoch` |
| `asr.final` | `{type:"final"}` | 同上，`revision` 为最终值 |
| `asr.error` | `{type:"error"}` | `error`、`epoch` |

- 每个已 `claim` 的 utterance 恰好一个 `final` **或** 一个 `error`，二者不并存（ADR-019 决策 5）。
- 旧 `epoch` 事件在客户端侧按 `epoch` fencing 丢弃并计数，与 P3 代次隔离同构。

## 能力声明口径

`ProviderCapabilities` 如实填写，Registry 只认 `yes`：

| 字段 | 取值 | 依据 |
|---|---|---|
| `location` | `local` | 模型在本机进程内推理，音频不出机 |
| `streaming` | `yes` | 10 ms 帧实时喂入并产出 partial（`TEST-ASR-003`） |
| `partial_results` | `yes` | 引擎 streaming 解码产出 partial（`TEST-ASR-001`） |
| `timestamps` | `yes` | `SampleRange` 由会话层维护 |
| `revision` | `yes` | partial revision 单调 |
| `cancellation` | `yes` | `close`/`cancel` 后零后续事件 |
| `session_resume` | `no` | P4 不实现跨进程断点续识别；重连靠 `prime` 预滚 |
| `tool_calling` / `barge_in_signal` / `text_audio_alignment` | `no` | ASR 不适用 |
| `languages` | `["zh-CN","en"]` | 本地 `bilingual-zh-en-int8` 权重语言覆盖 |
| `max_session_seconds` | `null` | 未声明上限，由客户端会话生命周期管理 |
| `resource_profile` | `expected_rss_mb: null`、`needs_gpu: false`、`needs_network: false` | PSS 由 P4 实测后填入报告，不预先虚报 |

## 错误、超时与恢复

- `finalize` 超时 3 s（`TEST-ASR-006`，容差 ±0.5 s）：丢弃该 utterance、产出 `error`、要求复述；不产生迟到 `final`。
- 背压：ring 满或引擎未取走结果时 `push` 返回 `backpressure`，由客户端丢弃最旧帧并置 `discontinuity`，不阻塞采集线程。
- 引擎崩溃：服务进程退出，客户端按退避重连一次，用预滚缓冲 `prime` 后重新 `claim`；连续两次失败进入 `FAILED` 并如实报错。
- `close`/`cancel` 幂等：返回后不得再产出任何事件。

## 诊断指标

`asr.stats` 返回：`partial_count`、`final_count`、`error_count`、`finalize_timeout_count`、`rejected_stale_frames`、`backpressure_count`、`ring_overflows`、`resample_ratio`、`engine_restarts`。E4 证据原样收录这些计数，不修饰。

## 资源与配置

- 模型目录、线程数、语言由配置引用，路径经 P2 路径解析器（相对路径、`~`、`${HOME}`、`${DIIS_ROOT}`）解析；禁硬编码 `/home/<用户名>`（[docs/17](17-COMPATIBILITY-POLICY.md)）。
- 模型与依赖只放持久盘，禁 `/tmp`；sherpa 与 ORT 固定单一组合（`$ORIGIN` RPATH），禁 `LD_LIBRARY_PATH` 混链。
- ORT 线程数默认 2（受 RK-12 内存余量约束），实测后可在配置中调整并记录 PSS。
- ASR 服务 PSS 单独统计，不计入 ADR-006 的 350 MB 口径，但须在 P12 整机观察中如实列出。

## 与后续阶段的衔接

- P6：AEC 与插话门控只消费 `AsrEvent`，不需要知道引擎实现；`Explicit Stop Only` 期间 ASR 仍可运行，但不得触发自动打断。
- P8：编排层通过 `ASRProvider` 打开会话，`prime`/`claim` 由 `AudioSource` 的起声判定驱动。
- P10：切换测试要求两个 ASR 实例（真实 + Mock 或双实例），会话边界以 utterance 为准（`TEST-ASR-009`）。
