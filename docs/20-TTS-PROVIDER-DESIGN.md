# TTS Provider 设计

> 文档版本 0.3.1 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [进程与拓扑](#进程与拓扑) · [控制面协议](#控制面协议) · [数据面与格式转换](#数据面与格式转换) · [引擎接缝](#引擎接缝) · [会话层状态机映射](#会话层状态机映射) · [事件映射与身份](#事件映射与身份) · [能力声明口径](#能力声明口径) · [错误、超时与恢复](#错误超时与恢复) · [诊断指标](#诊断指标) · [资源与配置](#资源与配置) · [与后续阶段的衔接](#与后续阶段的衔接)


## 范围


本文定义 P5 的 TTS 服务进程边界、IPC 契约、引擎接缝、会话状态机与播放消费链路，是 P5 实现与验收的依据。设计裁决见 [ADR-020](../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md)；对外类型契约仍以 P1/P2 冻结的 [diis-v0.3.schema.ts](../schemas/diis-v0.3.schema.ts) 与 `provider-events.schema.json` 为唯一权威，本文不新增或修改任何公开类型与冻结 Schema。

当前阶段状态：P5 规格基线已获批准（2026-12-26 `/to-spec` 确认，spec issue **#55** `[P5] TTS Provider 实施规格（spec）` 已发布，标签 `ready-for-agent`；设计裁决见 [ADR-020](../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md)），实现尚未开始，`TEST-TTS-001..007` 全部为 `PLANNED`。开工前规格门禁已完成；阶段出口门禁为独立人工签字（[lifecycle/P5/05](../lifecycle/P5/05-PHASE-ACCEPTANCE.md) APPROVED + Documentation Gate 13 项），与 P4 可独立签字，但 P6 入口要求 P4 与 P5 均签字通过。

**非目标**（P5 明确不做）：

- 音色克隆、参考音频定制音色、模型微调或重训；Genshin 语料训练（留作后续独立训练方案另行报批，见 RK-19）。
- 非默认语速调节（`voice.rate` 仅支持 `1.0`，见「能力声明口径」与 DEC-P5-001）。
- LLM 流式 token 的自动切句（切句归属后续编排层，Provider 每次消费一个完整 `TtsSegment.text` 快照）。
- Playback Lease 多源仲裁与 Protected Barge-in 语音插话决策（归 P6/P7；P5 只保证自身合成取消与播放切换的样本隔离）。
- 第二真实 TTS 候选接入实时服务链路（`vits-melo-tts-zh_en` 仅做离线同集选型评估，见 [docs/21](21-CHINESE-TTS-QUALITY-SPEC.md)）。

## 进程与拓扑


```mermaid
flowchart LR
  subgraph TS["调用方 / TS 侧"]
    P["TtsServiceProvider (src/tts/)"]
    M["MockTtsProvider (P2, final 语义对齐)"]
  end
  subgraph T["diis-tts-ltvox-service (每 session 独占一个 OS 进程)"]
    S["TTS 会话与队列层"]
    E["ITtsEngine"]
    L["LtVoxEngine (真机)"]
    F["FakeTtsEngine (CI)"]
  end
  subgraph PB["播放验收链路 (E4)"]
    TP["TS 播放转发脚本"]
    ND["native 播放驱动 (重采样+背压门控+PlaybackController)"]
    PS["pipewire_playback_sink (PW_DIRECTION_OUTPUT)"]
    SP["PipeWire Sink (稳定 node.name)"]
  end
  P -->|"spawnTtsService 拉起独立子进程"| T
  P <-->|"UDS 0700 控制面 JSON (tts.*)"| S
  P -->|"memfd SPSC ring 读取 PCM"| S
  P -->|"TtsEvent.audio (协商格式 PCM)"| TP
  TP -->|"长度前缀二进制 PCM 管道"| ND
  ND --> PS --> SP
  E -.-> L
  E -.-> F
```

- **每 session 独占进程**：`TtsServiceProvider.open()` 每次通过内部 `spawnTtsService` 拉起一个独立的 `diis-tts-ltvox-service` 子进程（二进制命名对齐 [docs/03](03-DIIS-0.3-INTERFACE-SPECIFICATION.md)），并完成 `hello` 握手与 `tts.ring` memfd 挂载后返回 `TTSSession`。不同 session 之间绝不共享进程，因此上游全局 `acoustic`/`vocoder` 指针与共享 arena 不可能跨 session 冲突（RK-13）。
- **生命周期回收**：`session.close()` 正常回收子进程（先 `tts.close` 请求、再 SIGTERM，1 s 未退出则 SIGKILL）并删除 0700 临时目录；`session.cancel()` 先本地停止派发事件并发出取消信号、随后立即终止子进程回收资源。`open()` 中途任何一步失败都执行同等清理。所有测试必须在 `finally` 中释放 session（[CODING_STANDARDS](../CODING_STANDARDS.md) 第 4 条）。
- **目录与权限**：socket 父目录由 `spawnTtsService` 用 `mkdtemp` 创建（权限 `0700`），或调用方显式传入 `socketPath`（父目录必须 `0700`，服务端启动时 `stat` 校验，不符即拒启）。UDS 连接校验 `SO_PEERCRED`。
- **TS 进程内分层**：`src/tts/` 包含 `provider.ts`（`TtsServiceProvider` 与 `TtsServiceSession`——会话/状态机/事件流映射均在此文件，无独立 `session.ts`）、`config.ts`（服务二进制与模型路径的 P2 可移植解析与 `DIIS_TTS_*` 覆盖）、`connection.ts`（控制面请求响应与异步事件）、`frame-ring.ts`（复用 P3/P4 环布局读取 PCM）、`spawn.ts`（`spawnTtsService` 与默认 `npm run test:native:tts` 构建提示）、`protocol.ts`、`index.ts`（导出 `TtsServiceProvider` 与 `registerTtsServiceProvider(registry, options)`，测试与生产共用同一注册路径）。
- **构建开关**：`DIIS_BUILD_LTVOX_TTS` 默认 OFF；CI 使用 `DIIS_BUILD_MODEL_SERVICES=ON`（或专用 `DIIS_BUILD_TTS_SERVICE` 开关，接入现有 `npm run test:native:model-services`）编译 `diis-tts-ltvox-service` 配 `FakeTtsEngine`，不依赖上游源码、权重或 PipeWire。开启 `DIIS_BUILD_LTVOX_TTS=ON` 时才编译 `LtVoxEngine` 与上游引擎源文件。

## 控制面协议


复用 P3 冻结帧格式：4 字节大端长度 + UTF-8 JSON（上限 1 MiB），`protocol_version="0.3"`、`schema_revision=1`。连接先交换 `hello` / `hello_ack`（与 ASR 服务一致），随后逐条请求/响应；响应在请求带 `request_id` 时原样回显。所有失败响应统一为 `tts.rejected {code, message}`，`code` 取 `INVALID_ARGUMENT`、`UNSUPPORTED`、`STALE_EPOCH`；PCM 字节永不进入任何 JSON 帧。

| 请求 `type` | 必填字段 | 可选字段（缺省） | 成功响应 `type` 与字段 | 主要拒绝原因 |
|---|---|---|---|---|
| `tts.open` | `session_id`、`epoch` | `voice_id`（`ltvox-01`）、`style`（1 natural）、`language`（`zh-CN`）、`sample_rate`（16000）、`channels`（1）、`format`（`s16le`） | `tts.opened {session_id, epoch, voice_id, style, sample_rate, channels, format}` | 非 IDLE；`rate` 非 1（客户端侧拦截）；未知 `voice_id`；格式不在支持表（`UNSUPPORTED`） |
| `tts.ring` | — | `capacity`（256）、`generation`（1）、`ring_bytes`（0）、`has_fd`（false） | `tts.ring_ok {ring_bytes, capacity, ring_pid, ring_fd, generation, sample_rate, channels, ctrl_size, slot_bytes, ...}`（字段布局与 `asr.ring_ok` 对称，含 `FrameHeader` 偏移） | `capacity` 非 2 的幂或 >65536、布局不符、重复挂载 |
| `tts.speak` | `segment_id`、`revision`、`text`、`final` | `attempt_id`（由客户端生成或递增） | `tts.speak_accepted {segment_id, revision}`（已入队或立即替换未提交旧 revision） | 状态为 FAILED/CANCELLED/CLOSED（`INVALID_ARGUMENT`）；`revision` 非正整数或倒退；`final` 非布尔；含声线标签 |
| `tts.end` | — | — | `tts.end_ack {status}`：已排空会话同步发 `tts.ended` 时回 `"ended"`，否则回 `"draining"`（`tts.ended` 仍异步下发后关闭事件流） | 已 `end`（幂等回 `tts.end_ack`） |
| `tts.cancel` | — | `reason` | `tts.cancelled {}`（置 session 取消标志、清队列、中止在途 `ch8_say_utf8`） | 幂等：已取消/关闭也回 `tts.cancelled` |
| `tts.stats` | — | — | `tts.stats {...}`（见「诊断指标」） | 无 |
| `tts.close` | — | — | `tts.closed {}`，随后服务端关闭连接 | 无 |

服务端异步事件（经同一 UDS 下发元数据，不含 PCM）：

| 服务事件 `type` | 线上字段 | 说明 |
|---|---|---|
| `tts.audio_ready` | `segment_id`、`revision`、`chunk_index`、`byte_length`、`epoch`（另含 `ring_write_pos` 供校验） | 对应 `tts.audio_ready` envelope 的 payload 元数据口径（`provider_id`/`provider_instance_id` 在 TS 侧组装时补齐）；PCM 字节由客户端按顺序从 memfd ring pop 取出 |
| `tts.segment_done` | `segment_id`、`revision`、`epoch` | 仅 `final=true` 的最新有效 revision 收尾后发出一次 |
| `tts.error` | `segment_id`（可空字符串表示会话级）、`error_code`、`error_message`、`retryable`、`epoch` | 终态错误；发出后该 session 不再产出任何后续事件 |
| `tts.ended` | `epoch` | `end()` 排空完成标志，随后事件流关闭 |

**ring 附着路径**：与 P4 对称，Node 不能收发 `SCM_RIGHTS`，因此 `diis-tts-ltvox-service` 创建 memfd SPSC ring，`tts.ring_ok` 返回 `ring_pid`/`ring_fd` 与布局，TS 客户端经 `/proc/<ring_pid>/fd/<ring_fd>` 附着并只读消费（`FrameRing::pop` 语义由 TS 侧按同一槽位 `seq` seqlock 规则实现或复用 `src/asr/frame-ring.ts` 模式），同时服务只在 ring 写槽位发布 PCM、通过控制面发元数据。双方维护一致的读游标推进责任：**服务只写槽位和 `write_pos`，只有 TS 客户端推进 `read_pos`**（保证 SPSC 语义）。native 验收 harness 直连模式可由 harness 自己 pop（见「与后续阶段的衔接」前播放链路说明，E4 正式播放路径经 TS 客户端 pop 后转发给 native 播放驱动，杜绝两个消费者抢同一 ring）。

## 数据面与格式转换


- **引擎原始输出**：`ch8_sample_rate()` 恒为 `16000`，`Ch8PcmSink` 每次回调 200 个 `int16_t` 样本（12.5 ms）。服务桥接把每次回调拷贝进内部缓冲，累积并按目标输出格式切块。
- **重采样归属服务引擎出口**：服务根据 `tts.open` 协商的 `sample_rate` 对 16 kHz 单声道流做重采样：
  - `16000`：1:1 直通。
  - `24000`（16k × 3/2）与 `48000`（16k × 3）：采用无外部依赖的确定性窗 sinc 多相插值（有理整数比 L/M 的每相位固定抽头表，抽头按输入样本定位、按相位 DC 归一；截止频率按输入奈奎斯特约束取 7.2 kHz，长度固定 48 抽头；不依赖重采样后改变时钟时长）。相位游标与输入滑窗跨调用保持，任一输出样本只由其完整 K 抽头输入窗口决定，故分块喂入与整段喂入逐字节一致（分块策略即文档化口径：非整周期正弦经 24k/48k 后主频、幅度守恒，无镜像边带、无变速）。内部时长误差设计目标 ≤0.5%，验收硬线为 `TEST-TTS-006` 的 ≤1%。
  - 声道固定 `channels=1`、样本格式固定 `"s16le"`（`AudioFormat` 类型为 `{sample_rate, channels, format: "s16le"}`）。`f32le`、2 声道、32000 Hz 等一律 `UNSUPPORTED`。

- **分块粒度与序号**：服务把重采样后的 PCM 按固定块大小（默认每块 960 个输出采样，即 16k 下 60 ms、24k 下 40 ms、48k 下 20 ms，均可被 10 ms 整除）写入 memfd ring 的槽位（`payload_bytes` 上限 8192，960×2=1920 字节远小于上限），每块对应一个递增 `chunk_index` 与一条 `tts.audio_ready` 元数据；TS 客户端按序 pop 后组装 `TtsEvent.audio`。`final=true` 尾块不足一块时以实际样本数补齐写槽并在最后一块后发 `segment_done`；`final=false` 在文本快照全部合成完后结束该 `attempt_id` 但**不发 `segment_done`**。
- **输入粒度与输出块对齐（非 16k 出口）**：引擎回调固定 200 样本（12.5 ms @16k），在非 16k 协商率下 200 样本对应 `ceil(200×L/M)` 个输出样本（24k 为 300、48k 为 600），与 960 输出样本的块边界互不整除，回调边界必然落在块内部。对齐规则：重采样只按样本推进，故**每块 `payload_bytes` 恒为偶数且按 s16le 样本边界对齐（960×2=1920 字节整块 + 尾块实际样本数×2）**，`start_sample`/`end_sample` 按输出样本连续计数；单条输出流的总样本数为 `ceil(N_input×L/M)`（相对精确时长的误差恒 < 1 个输出样本，任意 ≥10 ms 流满足内部 ≤0.5% 目标）。引擎流结束时先冲刷重采样器尾窗（尾抽头按零延拓，见 `native/services/tts-ltvox/resampler.h` 头注），再按同一规则切满块与实际长度尾块。TS 客户端零信号处理，原样透传协商格式字节。
- **数据面无丢失**：TTS 合成 PCM 是已生成内容流，服务到 TS 之间**不允许 drop-oldest 丢样本**。若 TS 读取慢于服务合成，服务写 ring 前检查可用槽位（`write_pos - read_pos < capacity`），满则阻塞等待（同时监听 session 取消标志以便随时中断等待），并计入 `ring_backpressure_count`；严禁覆盖未读槽位。

## 引擎接缝


```cpp
class ITtsEngine {
 public:
  virtual ~ITtsEngine() = default;
  // 初始化模型/词库；路径缺失、不可读、在 /tmp 下或模型校验失败返回 false（拒启）。
  virtual bool init(const TtsEngineConfig& cfg) = 0;
  // 同步执行一个文本快照的合成；通过 Sink 回调吐出 16 kHz mono PCM16（每回调 200 样本）。
  // Sink 返回非零时立即中止并返回上游错误码（取消类返回 -15）。
  virtual int synthesize(const std::string& utf8_text, int style, int default_voice,
                         TtsPcmSink sink, void* user, TtsSynthStats* out_stats) = 0;
  virtual std::string last_error() const = 0;
  virtual std::string name() const = 0;  // "ltvox" | "fake"
};
```

- **`LtVoxEngine`（`--engine ltvox`，仅 `DIIS_BUILD_LTVOX_TTS=ON`）**：DIIS 自有桥接 TU 实现（已对照上游源码核实符号契约）：
  - `Ch8Voice` 三个 blob：`acoustic` 指向 `models/u16/acoustic.shared`（magic `LV16U002`），`vocoder` 指向 `models/u16/vocoder16.bin`（magic `N16V32V1`），`lexicon` 指向 `models/speech16.lex`（magic `CH8LEX01`），`size` 字段为对应字节长度。
  - **声线绑定**：上游 `main/engine/stream8.cpp` 以 `extern "C" const uint8_t ch8_speaker01[], ch8_speaker02[], ch8_speaker03[]` 引用三个外部声线表数组（magic 依次为 `LV16S201`、`LV16S202`、`LV16S203`），并在本文件内定义 `int ch8_voice_select(unsigned id)`（合法 `id` 为 1–3，`id=1` 选 `ch8_speaker01`，静态默认选中第 1 个）。DIIS 桥接 TU 在 `extern "C"` 中定义 `ch8_speaker01/02/03` 三个数组存储，启动时分别从 `01.spk`/`02.spk`/`03.spk` 读入（各 12,784 字节）并校验 magic。每次 `synthesize` 调用 `ch8_say_utf8` **之前**先调 `ch8_voice_select(default_voice)`（`ltvox-01/02/03` 分别映射 `1/2/3`，返回值非 0 视为引擎初始化/配置错误），满足 `live8.h`「每次独立调用前应用默认声线」的要求。由于 `speak` 已在入口拒绝 `[01]`/`[02]`/`[03]` 文本标签，合成过程中声线不会被文本改变。
  - **调用入口与参数**：`ch8_say_utf8(&voice, text, size, style, scratch, bytes, sink, user, &stat)`（`style` 0–3）。服务每次合成一个 `TtsSegment` 快照调一次该函数；内部 `attempt_id` 与取消标志通过 `sink` 的 `user` 上下文结构传递，`sink` 返回 0 继续、非 0 中止。
  - **编译宏与桥接符号自给**：上游 `stream8.cpp` 要求定义 `CH8_RING` 且 `CH8_DMA_FRAMES=1`（否则 `#error`），并按上游 `core/chotu8.h`/`flags.inc` 的主机配置启用 staging/flow 相关宏。若启用 `CH8_C3_STAGED`（或链接 `pair16.inc` 等内联单元需要），桥接 TU 须定义上游 `main/` 与固件 `assets.S` 原本提供的外部符号（如 `ch8_acoustic`/`ch8_vocoder` 全局绑定、arena/`ch8_voc_buf`/`ch8_wide_buf` 存储与 8/16 字节对齐的工作区绑定，以及非 ESP 环境下需要空实现的 `ch8_preload` 等钩子——**以链接器未定义符号报告为清单逐项在上游源码中核对原型后实现，不复制 kit 代码**）。`esp_timer.h` shim 用 `<chrono>` 的 `steady_clock` 提供 `esp_timer_get_time()`（返回微秒，单调递增）。
  - **内存与 scratch**：`scratch` 与 `bytes` 使用启动时分配的 8 字节（必要时 16 字节）对齐连续工作区（大小与布局按上游 `c3_arena.h`/`chotu8.h` 配置常量与 `ch8_voice_bytes()` 确定，工作区须与内部 staging arena 同一区域约束按上游 `stream8`/`live8` 注释核对），仅由本进程唯一合成线程使用；初始化时计算并打印分配字节数。

- **`FakeTtsEngine`（`--engine fake`，默认 CI 路径）**：确定性假引擎，输入文本长度映射为固定时长的合成 PCM（如每汉字/字符映射 40 ms 正弦或固定波形，采样率恒 16 kHz，按 200 样本块回调），用于验证流式分块、revision 替换、取消、超时与背压，**不用于生成任何音质/CER/首包 E4 结论**。
  - 故障注入参数（按触发点命名，每个配行为测试，遵循 `CODING_STANDARDS` 第 5 条）：
    - `--fault-first-chunk-delay-ms N`：首块前额外延迟 N ms（验证首包超时与 `001` 计时）。行为测试：ctest `first_chunk_watchdog_timeout_is_single_failed_terminal`、`watchdog_abort_uses_the_fence_like_cancel`，契约「P5-V4 真实：首包超时 >3s → 唯一 TIMEOUT 终态 FAILED 且零后续事件」与「P5-V4 真实客户端：首包超时上报唯一 TIMEOUT error 并关闭事件流」。
    - `--fault-inter-chunk-delay-ms N`：块间额外延迟 N ms（验证块间超时；每次 Sink 回调返回后也覆盖尾块到调用返回的等待，N < 2000 时为「回调持续到达不触发」的计时对照组）。行为测试：ctest `inter_chunk_watchdog_stays_reset_while_callbacks_keep_arriving`、`tail_block_wait_is_covered_by_the_same_watchdog`，契约「P5-V4 真实：块间超时 >2s 无回调 → TIMEOUT 终态且无迟到 segment_done」与「P5-V4 真实：回调持续到达时看门狗不触发（计时断言）」。
    - `--fault-sink-error-after-chunks N`：第 N 次 Sink 回调后让引擎自行返回 `-15`（不去问会话 Sink，会话取消标志与 `attempt_id` 栅栏均未动），测试 `-15` 非取消映射 `UNAVAILABLE`（仅 CI 注入路径直接模拟引擎返回 `-15` 而 session 取消标志未置位）。`N=0` 是「首个已提交输出块之后」的简写（= 5 次 200 样本回调）。行为测试：ctest `non_cancel_sink_fault_maps_to_unavailable_and_stops_the_queue`、契约「TEST-TTS-005 真实：-15 三态各有确定终态」与「TEST-TTS-005 真实客户端：非取消 -15 上报 error，取消竞态零 error」。
    - `--fault-sink-hold-at-callback N` + `--fault-sink-hold-ms M`：让引擎在第 N 次 Sink 回调处先停驻 M ms 再继续（未与上一条联用时不返回任何错误码，即**纯竞态窗口**）。与 `--fault-sink-error-after-chunks` 同点联用时，停驻发生在返回 `-15` 之前，于是 `cancel()` 落在该 `-15` 之前还是之后由 M 决定而非由时序运气决定；单独使用（N=0，M>0）则可把「attempt 已在 `ch8_say_utf8` 内但尚未提交任何块」这一在途窗口钉住，用于验证 revision 中止复用同一个 `-15` 却不进 `CANCELLED`。行为测试：ctest `cancel_during_synthesis_classifies_minus15_as_cancellation`、`sink_fault_before_cancel_keeps_failed_terminal_unique`、`sink_hold_window_pins_inflight_revision_abort`，契约「TEST-TTS-005 真实：-15 三态各有确定终态」「TEST-TTS-005 真实：在途 revision 中止复用同一个 -15 却不进 CANCELLED」「TEST-TTS-005 真实客户端：非取消 -15 上报 error，取消竞态零 error」。
    - `--fault-model-invalid`：模拟引擎返回 `-14`（验证 `UNAVAILABLE`/拒启；启动期缺失/坏 blob 拒启由「LTVOX 拒启」契约与 `diis_tts_ltvox_reject_tests` 覆盖）。行为测试：ctest `error_code_mapping_table`、`runtime_negative_code_mapping_per_code`，契约「P5-V4 真实：运行期 -14 → UNAVAILABLE(retryable:false) + FAILED + 原始码入 message 与脱敏日志」。（启动期 `-14`/坏 blob 拒启已有测试：`tests/contract/tts-ltvox-service.test.ts` 拒启用例与 ctest `diis_tts_ltvox_reject_tests`，本切片引用不重跑。）
    - `--crash-after-chunks N`：吐出第 N 块后 `abort()`/退出，模拟进程崩溃（验证客户端断连终态处理与孤儿回收）。行为测试：契约「P5-V4 真实：--crash-after-chunks 与外部 kill -9 → 唯一终态 error、无 zombie、新 open 起新进程」。

## 会话层状态机映射


严格实现 [docs/05](05-STATE-MACHINES.md) 的 TTS Generation 状态机（`IDLE`、`GENERATING`、`COMPLETE`、`CANCELLED`、`FAILED`），同时映射 session 级关闭：

```mermaid
stateDiagram-v2
  IDLE --> GENERATING: speak (入队首个可执行段)
  GENERATING --> COMPLETE: segment_done (final=true 音频全部产出)
  GENERATING --> GENERATING: revision (未提交段更高 revision 替换) / 下一段 speak
  GENERATING --> CANCELLED: cancel (session 级)
  GENERATING --> FAILED: error (超时 / 非取消 -15 / 引擎或进程故障)
  COMPLETE --> GENERATING: speak (下一段)
```

> `cancel()` 的三态判定与 `tts.ended` 排空时机见[错误、超时与恢复](#错误超时与恢复)「取消与 `-15` 三态判定单点」。
>
> 图内迁移边与 [docs/05](05-STATE-MACHINES.md) TTS Generation 完全一致。非 `GENERATING` 状态下的 `cancel()`/`close()` 属于会话关闭操作（关闭事件流并回收服务子进程，此后不再产生任何 `TtsEvent` 且 `speak` reject），不在 `docs/05` Generation 状态机中新增迁移边；仅 `GENERATING` 状态下的 `cancel` 按冻结图迁移到 `CANCELLED`。

| 状态 | `speak` | `end` | `cancel` | `close` | 超时与错误 |
|---|---|---|---|---|---|
| `IDLE` | 接受并入队，进 `GENERATING`（若此前 `end` 已调则 reject） | 置输入结束标志；队列空则事件流直接结束（发 `tts.ended`），此后拒绝一切新 `speak` | 会话关闭：关闭事件流并回收子进程，此后零 `TtsEvent`、`speak` reject（无 Generation 状态迁移） | 关闭并回收进程 | 无 |
| `GENERATING` | 不同 `segment_id`：FIFO 入队不抢占；同 `segment_id` 更高 `revision`：仅在该 segment 未发出任何 `audio` 时替换（在途则段内中止旧调用，`GENERATING → GENERATING`） | 拒新 `speak`，继续合成剩余队列，全部完成后结束事件流 | 中止在途、清队列、进 `CANCELLED`，客户端零后续事件 | 立即终止并回收 | 当前合成 attempt 首包 >3 s 或块间 >2 s → `TIMEOUT` `error` → `FAILED` |
| `COMPLETE` | 新 `segment_id` 允许（`COMPLETE → GENERATING`）；已 `final=true` 完成的旧 `segment_id` 再 `speak` reject `INVALID_ARGUMENT` | 同 `IDLE` 排空语义 | 会话关闭（同 `IDLE` 的 `cancel` 语义，终止后续一切事件） | 关闭并回收进程 | 无 |
| `CANCELLED` | 一律 reject `INVALID_ARGUMENT`（`docs/05` 禁 `CANCELLED→GENERATING`） | 幂等忽略（不排空、不发 `tts.ended`） | 幂等（`cancel_count` 不重复计数） | 关闭回收（`tts.stats` 仍报 `CANCELLED`，终态不被 `CLOSED` 覆写） | 不再产生任何 `TtsEvent` |
| `FAILED` | 一律 reject（`INVALID_ARGUMENT`/`UNAVAILABLE`） | 幂等忽略（不排空失败会话） | 幂等（不重复发 error，不改写终态） | 关闭回收（`tts.stats` 仍报 `FAILED`） | 无 |

- **单 worker 串行与在途句柄**：服务端一个合成 worker 线程按 FIFO 从 segment 队列取任务；每次启动一个 `ch8_say_utf8` 调用时分配单调递增的内部 `attempt_id`。`tts.audio_ready` 携带的块只有在服务写出前核对「`attempt_id == 当前最新有效 attempt_id` 且 `!session_cancelled`」才允许写入 ring 与发通知。revision 替换与 `end` 排空互斥在同一互斥锁/事件循环内完成。
- **`speak()` Promise 与 reject 映射**：TS 侧 `speak` 在本地校验通过（参数合法、状态非 CANCELLED/FAILED/CLOSED、未对已 `final=true` 段或已发 `audio` 段发起新 revision）且收到 `tts.speak_accepted` 后 resolve；校验失败或收到 `tts.rejected` 时 reject 带 `code` 的 Error（`DiisError` 对应字段），**不发 `TtsEvent.error`**。
- **`end()` 用法约定**：`end()` 返回的 Promise 在 `tts.ended` 收到后 resolve；调用方必须在等待 `end()` 之前或同时持续消费 `session.events()`（标准模式：`const p = consume(session.events()); await session.end(); await p;`），文档与示例均给出此模式，避免队列满或事件积压导致死锁。**边界**：若调用方在 `await end()` 之前/期间停止消费 `events()`，服务端可能因数据面背压（worker 阻塞在满环等待）既不下发 `tts.ended` 也不断连，此时 `end()` 不保证 resolve——该 Promise 的前进依赖事件流被持续排空，停止消费属于调用方违反本消费契约。`end()` 排空时对于从未收到 `final=true` 的 `final=false` 段，其最后一次 `speak` 的音频照常播完发出但不补发 `segment_done`。

## 事件映射与身份


TS 侧把服务事件与 ring PCM 组装为冻结的 `TtsEvent`：

| `TtsEvent` | 字段来源 | 规则 |
|---|---|---|
| `audio` | `type:"audio"`、`segment_id`、`revision`、`chunk_index`、`format`（`open` 协商格式）、`data`（从 memfd ring 读出的 PCM `Uint8Array`）、`epoch` | 按 ring 写入顺序与 `tts.audio_ready` 顺序一一对应；客户端核对 `byte_length` 与实际读取字节数一致，不一致按 `UNAVAILABLE` 故障处理；只派发当前活跃 `attempt_id` 对应的块 |
| `segment_done` | `type:"segment_done"`、`segment_id`、`revision`、`epoch` | 每个以 `final=true` 成功完成的 `segment_id` **恰好一次**；已替换旧 revision 或 `final=false` 永不发 |
| `error` | `type:"error"`、`error`、`epoch` | 整个 session 最多一个终态 `error`；发出后关闭事件迭代器，后续零事件 |

- **epoch 隔离**：`session_id` 与 `epoch` 来自 `open(OpenOptions)`；所有上抛事件的 `epoch` 恒等于 `open` 传入的 `epoch`。收到控制面消息携带的其他 `epoch` 一律丢弃并计入 `stale_epoch_count`。
- **revision 校验与声线标签**：`revision` 从 1 开始，同一 `segment_id` 的新 `speak` 必须严格大于该 segment 已见的最大 `revision`（同 `revision` 重复 `speak` 视为参数错误 reject `INVALID_ARGUMENT`，保持简单确定；重试同一 revision 由调用方递增 revision 完成，见 `docs/05`「仅未提交任何音频的段可重试」）。声线标签采用唯一拒绝正则 `/\[(?:01|02|03)\]/`（上游 `ch8_say_utf8` 仅识别精确的 `[01]`/`[02]`/`[03]` 三个标签，见 `live8.h`；其余方括号内容不属于上游声线标签，按普通文本处理）。
- **上游部分音频后报错**：上游注释指出「后续子句失败前可能已发出部分音频」。若某 `attempt_id` 已发出过 `audio` 后引擎返回负码：
  - 属于正常取消（session cancel）→ 不发 error，进 `CANCELLED`。
  - 属于 revision 替换中止 → 丢弃旧 revision 后续，不发 error、不发 `segment_done`，立即开始新 revision（已发出给事件流的旧 revision `audio` 块已在消费者手中，不回滚声称未播，符合 `docs/05` Cancel 说明；调用方编排层负责不要对已播放内容声称未播，而 P5 Provider 保证不提交旧 revision 的**剩余**音频与完成事件——这里与 003 判据「旧 revision 提交数=0」的对应关系明确如下：003 的测试场景前置为「段未提交」，在该窗口内替换后旧 revision 的块提交数严格为 0；对已开始发 `audio` 的场景协议直接 reject 新 revision，因此**任何时刻都不存在已发 `audio` 的 segment 发生 revision 切换**）。

- **提交语义统一性说明**：由于 Q9/DEC-P5-003 规定「发出任一 `audio` 后即拒绝更高 revision」，上一条「部分音频后报错」只可能来自**超时或引擎故障**（而不是 revision 替换），此时发一次 `error` 进 `FAILED` 且不补 `segment_done`，完全符合「终态唯一」。而 revision 替换引发的旧调用中止发生的前提是旧调用**尚未向 TS 发出任何 `audio`**，因此旧 revision 的音频零事件流出，无重读前缀风险，003 与 `docs/05` 同时严格满足。

## 能力声明口径


`TtsServiceProvider.capabilities()` 如实返回：

| 字段 | 取值 | 依据 |
|---|---|---|
| `provider_id` | `"tts-ltvox-local"`（可经 options 覆盖） | 本地 TTS |
| `kind` / `protocol_version` | `"tts"` / `"0.3"` | 冻结常量 |
| `location` | `"local"` | 本机推理，音频与文本不出机 |
| `streaming` | `"yes"` | 音频分块流式回调（注意：文本须按 `TtsSegment` 完整快照给入，不承诺 token 级增量文本流） |
| `cancellation` | `"yes"` | `cancel()` 幂等，resolve 后零后续事件（`TEST-TTS-005`） |
| `session_resume` | `"no"` | 不提供跨进程断点续合成 |
| `partial_results` | `"no"` | TTS 不产文本 partial |
| `revision` | `"yes"` | 支持未提交段 revision 替换（`TEST-TTS-003`） |
| `tool_calling` / `barge_in_signal` / `timestamps` | `"no"` | P5 无字级时间戳对齐与插话信号（播放时间戳归 Playback 层） |
| `text_audio_alignment` | `"no"` | 无文本-音频字级对齐；交付按段粒度结算（`docs/03`） |
| `languages` | `["zh-CN", "en"]` | 上游词库为中英混读（PyPinyin + CMUdict 派生预编译词库） |
| `input_formats` | 空数组 `[]` | TTS 不吃音频输入 |
| `output_formats` | `{16000,1,"s16le"}`、`{24000,1,"s16le"}`、`{48000,1,"s16le"}`（以 `AudioFormat` 对象形式） | 原生 16k + 服务侧确定性上采样 24k/48k（`TEST-TTS-006`） |
| `max_session_seconds` | `null` | 未声明会话时长上限 |
| `context_limit_tokens` | `null` | 不适用 |
| `resource_profile` | `expected_rss_mb: null`（规格预算上限 ≤128 MB，E4 实测后可更新为实测值或保持 null 并在报告给实测值——本实现按 P4 诚实口径保持 `null`、报告给实测 RSS/PSS）、`needs_gpu: false`、`needs_network: false` | RK-12 约束与 ADR-006 口径（模型权重独立进程，PSS 单列） |

**语速与声线参数校验**：`open` 时 `voice.voice_id` 允许 `"ltvox-01"`（默认 01 男）/`"ltvox-02"`（女）/`"ltvox-03"`（女）；`voice.rate` 必须为 `1.0`，否则 `open` reject `UNSUPPORTED`（`retryable: false`）。`TtsVoice.language` 若为 `"zh-CN"` 或 `"en"` 接受（仅作元数据透传，上游词库自动分词），其他语言拒绝 `UNSUPPORTED`。`style` 不属于 `TtsVoice` 冻结字段，因此由 `TtsServiceProviderOptions.style`（0 bright、1 natural、2 clear、3 joyful，默认 1）在构造 Provider 时指定，并经 `tts.open` 下发服务。

## 错误、超时与恢复


- **超时阈值**（`docs/05` 硬上限，属状态机超时而非性能门禁；统一定义无分支）：
  - **首包超时**：当前 `attempt_id` 开始执行 `synthesize` 起，到第一次 PCM Sink 回调到达为止超过 3 s → `TIMEOUT`。
  - **块间超时**：首块回调到达后启用一个可重置 2 s 看门狗，每次 Sink 回调返回后重置该定时器；当定时器触发时若 `synthesize`/`ch8_say_utf8` 调用尚未正常返回（既无下一次回调也未置合成完成标志），即判定块间超时 → `TIMEOUT`。`synthesize` 正常返回时立即取消看门狗并走正常收尾（尾块后的调用返回统一由这最后一个 2 s 看门狗覆盖，不设单独分支）。
  - 触发任一超时后发唯一 `error {code:"TIMEOUT", retryable:true}`、通过桥接中止标志令 Sink 返回非零终止引擎调用、session 进 `FAILED` 终态。实现口径（#59）：首包/块间共用服务会话层的一个可重置 deadline（进入 `synthesize` 置 3 s、Sink 回调到达/返回推至 2 s、调用返回即取消，尾块后的等待由同一 deadline 覆盖，无第二计时器无「或」分支）；触发的中止动作与取消路径同源——置废当前 `attempt_id` 栅栏，令残余 Sink 回调全部按「栅栏已废」拒绝，`synthesize` 返回的 `-15` 走 #58 的静默丢弃分支，因此超时终态唯一、零后续事件、无迟到 `segment_done`；触发计数写入 `tts.stats` 的 `first_chunk_timeout_count`/`inter_chunk_timeout_count`。`TEST-TTS-001` 的首包 p95 ≤1.0 s 是性能验收门禁，远低于 3 s 状态机硬超时。
- **上游返回码映射表**：

| 上游返回 | 场景 | `ErrorCode` 映射 | `retryable` | 状态 |
|---|---|---|---|---|
| `-15` 且 session 取消标志置位 | session `cancel()` 主动中止 | 不发 `error`（正常取消） | N/A | `CANCELLED` |
| `-15` 且 session 未取消（真实 Sink 故障或内部错误） | Sink 写失败等 | `UNAVAILABLE` | `true` | `FAILED` |
| `-14`（无效模型）、启动加载 blob 失败 | 模型损坏/不匹配 | `UNAVAILABLE`（启动阶段直接拒启，不产生 session 事件；运行中返回 `-14` 则发 `error`） | `false` | 拒启 / `FAILED` |
| `-1` 参数、`-2` 非法 UTF-8、`-4` 需切分（超长）、`-5` 不支持或空文本 | 文本本身问题 | `INVALID_ARGUMENT` | `false` | 见下 |
| `-8` 无效声线标签 | 不应发生（上游标签已在 TS 拦截） | `INVALID_ARGUMENT` | `false` | 见下 |
| `-3` 词库错误、`-6` 输出缓冲不足、`-11..-13` 推理错误（及其余未列举负码） | 词库/引擎内部异常 | `UNAVAILABLE` | `false`（原始负码数值只写 `message` 描述与脱敏诊断日志，不新增 `ErrorCode`、不按子码放宽重试，issue-55 §其他错误映射） | `FAILED` |

- **取消与 `-15` 三态判定单点（#58 实现口径）**：桥接只在**一个时刻**裁决——`synthesize`/`ch8_say_utf8` 返回后、`run_segment` 持有 session 互斥锁的那一刻，按下列优先级判：
  1. `session_cancelled_`（或 `stop_`）置位 ⇒ 正常取消：不发 `error`、不再产出任何 `TtsEvent`，session 终态 `CANCELLED`；`cancel_count` 计一次（幂等重入不重复计数），`sink_fault_count` 不增。
  2. `session` 未取消但当前 `attempt_id` 栅栏已失效 ⇒ 段内 revision 中止：静默丢弃旧 attempt 的残余块与终态，队列继续跑新 revision，状态保持 `GENERATING`（`GENERATING → GENERATING`），**绝不**进入 `CANCELLED`，也绝不发 `error`。
  3. 两者皆未命中而返回码非零 ⇒ 真实 Sink/引擎故障：按上表映射（`-15` ⇒ `error{UNAVAILABLE, retryable:true}`），`sink_fault_count` 增一并进入 `FAILED`。
  裁决在锁内单点完成，且 `session_cancelled_`/`stop_` 一旦置位就不再回落，故三个分支的竞态结果唯一确定：先到的分支拥有唯一终态，后到的操作降级为幂等会话关闭（`close()` 亦不会把已记录的 `CANCELLED`/`FAILED` 覆写为 `CLOSED`，`tts.stats` 仍报告终止原因）。
  - 文本类负码（`-1`/`-2`/`-4`/`-5`/`-8`）策略：若发生在引擎吐出首块 PCM **之前**，作为该 segment 的局部失败处理还是整 session `FAILED`？为严格遵循 `docs/05`「`GENERATING --error--> FAILED`」与「终态唯一、恢复简单可判定」，P5 统一规定：**任何运行期合成负码（除正常取消外）都产生唯一 `error` 事件并使 session 进入 `FAILED`**（局部坏句不静默吞掉，也不在不明确的引擎残留状态下继续后续队列）。调用方若需容错跳过坏句，应在编排层先清洗文本并按需重开 session（Fallback 切备用 TTS 从下一段开始由 P10 `Switching Manager` 负责，`docs/05` Failure Recovery 一致）。原始负码数值只写脱敏诊断日志与 `message` 描述，不新增 `ErrorCode`。

- **进程崩溃与连接断开**：子进程异常退出或 UDS EOF 时，TS 客户端若 session 尚未进入 `CANCELLED`/`CLOSED` 且未发过终态 `error`，立即派发一次 `error {code:"UNAVAILABLE", retryable:false}` 并结束事件流；已发出的部分 `audio` 不回滚。客户端在 `finally` 中回收子进程。**不做自动重连重发已播文本**（`CODING_STANDARDS` 第 1/2 条与 ADR-005 Delivery 精神）。恢复方式由上层在 session 关闭后重新 `open`（全新子进程）并仅从未交付的文本段开始。
- **`open({signal})` 与 abort**：`OpenOptions.signal` 在 `open` 进行中 abort → 清理已 spawn 子进程并 reject；`open` 完成后 abort → 触发 `session.cancel("aborted")`。

## 诊断指标


`tts.stats` 响应字段（原样进入 E4 证据 JSON）：

- `state`：`IDLE`/`GENERATING`/`COMPLETE`/`CANCELLED`/`FAILED`（`CLOSED` 关闭后不再响应）。
- 计数器：`speak_accepted_count`、`segment_done_count`、`error_count`、`revision_replaced_count`（成功替换次数）、`stale_or_discarded_chunk_count`（因 `attempt_id` 失效而未写入 ring 或客户端丢弃的块数）、`cancel_count`、`synthesis_abort_attempt_count`（内部中止旧调用次数）、`first_chunk_timeout_count`、`inter_chunk_timeout_count`、`ring_backpressure_count`、`sink_fault_count`、`ignored_message_count`、`end_count`（受理 `tts.end` 的次数，幂等重入不重复计数）、`queued_segment_count`（尚未派发的段队列深度）。
- 最近/当前会话参数：`voice_id`、`style`、`sample_rate`、`channels`、`format`、`engine_name`、`active_segment_id`、`active_revision`、`active_attempt_id`。

客户端侧统计（供 `tts.stats` 对照与测试断言）：`received_audio_chunks`、`received_audio_bytes`、`emitted_segment_done`、`received_error_events`、`dropped_stale_epoch_events`。

## 资源与配置


- **上游路径与 pin**：构建时通过 `-DLTVOX_UPSTREAM_DIR=...` 或环境变量 `LTVOX_UPSTREAM_DIR` 指定上游 `ltvox-esp32c3` checkout；CMake 校验 `<dir>/models/u16/` 与 `<dir>/models/speech16.lex` 存在，并**强制要求该目录为含 `.git` 的 git checkout 且 `git rev-parse HEAD` 精确等于 `811d669b07eebcf96c9ad2b72fa022823eeef1c5`、`main/engine/` 目录无未提交修改**（无 `.git` 的 tarball 快照或不一致/脏目录一律 CMake 报错拒绝配置，杜绝未 pin 或本地篡改源码静默混入）。上游源码不复制进 DIIS git。可提供辅助脚本在获批后把上游 clone 到持久缓存目录（如 `${XDG_CACHE_HOME:-$HOME/.cache}/diis/ltvox-esp32c3`），禁放 `/tmp`。
- **运行期权重路径**：`LtVoxEngine` 参数：
  - `--acoustic <path>`（`acoustic.shared`）
  - `--spk-dir <dir>` 或显式 `--spk-01/--spk-02/--spk-03`（`01.spk`/`02.spk`/`03.spk`；声线偏置表布局若由上游 `acoustic` 结构直接引用则按其结构装载）
  - `--vocoder <path>`（`vocoder16.bin`）
  - `--lexicon <path>`（`speech16.lex`）
  - `--voice <01|02|03>`/`--style <0-3>`/`--engine`（`ltvox`|`fake`）/`--socket`/`--model-dir <dir>`（上游模型根目录，批量推导 acoustic/vocoder/lexicon/spk-*，与显式单路径同走启动校验）/`--help`。
  - 所有模型/词库文件启动时校验存在、非空、magic 匹配（`LV16U002`/`N16V32V1`/`CH8LEX01` 等，按上游 `acoustic8.h`/`text8.h` 常量）且**解析真实路径后不得位于 `/tmp` 或 `/var/tmp` 下**；任一不满足即打印错误到 stderr 并以非零退出码拒启（Q17/ADR-014 模型路径缺失拒启精神）。文件大小与 SHA-256 记入 `docs/21` 或自检报告（P0 已盘点，本阶段复核即可）。

- **可移植配置**：TS options 支持 `acousticPath` 等路径，经 P2 路径解析器展开相对路径、`~`、`${HOME}`、`${DIIS_ROOT}`；环境变量前缀 `DIIS_TTS_*`（如 `DIIS_TTS_SERVICE_BIN`、`DIIS_TTS_ACOUSTIC`、`DIIS_TTS_VOCODER`、`DIIS_TTS_LEXICON`、`DIIS_TTS_VOICE`），不硬编码 `/home/<用户名>`。
- **线程与内存**：进程内固定**单合成 worker 线程**（不启 OpenMP 线程池），主线程跑 UDS/ring 事件循环；CPU 亲和性不做硬绑核。模型 blob 常驻内存约 1.1 MB（加上词库 1.28 MB 共约 2.4 MB），scratch arena 由 `ch8_voice_bytes()` 决定（启动日志打印字节数）。`expected_rss_mb` 能力字段保持 `null`（不虚报），E4 报告记录实测 PSS 与 RSS HWM，设计预算预期 RSS ≤128 MB（作为观察预算而非未实测硬判据，RK-12）。

## 与后续阶段的衔接


- **播放验收链路（P5 内部）**：E4 实时播放用 TS 脚本驱动真实 `TtsServiceProvider.speak()/cancel()` 并消费 `events()`，把 `TtsEvent.audio` 的 PCM 连同目标格式通过长度前缀二进制管道实时推给 **native 播放驱动子进程**（`diis-tts-playback-harness`）。native 驱动内做 16k/24k→48k 重采样与 mono→stereo 10 ms（480 帧/通道，960 样本、1920 字节）组帧，经 2.0 s 逻辑水位背压门控提交给 P3 `PlaybackController` → `FrameRing`，由新增 `pipewire_playback_sink`（`PW_DIRECTION_OUTPUT`）按稳定 `node.name` 播放。`generation` 过滤与 `dropped` 统计按 ADR-020 决策 7 执行。
- **P6（AEC 与插话门控）**：P6 需要播放参考信号对齐 `reference_generation`，届时由编排层统一向播放侧注入参考信号；P5 的 `pipewire_playback_sink` 仅用于 P5 验收与听测，P6 若收敛播放参考通路可在其基础上扩展，不改变 P5 已签字的服务接口。P5 未实现 Playback Lease，因此不声称完成插话保护。
- **P7（Playback 与 Delivery）**：P7 定义正式 Staging Buffer 与 Submitted Frontier 账本，接管 `PlaybackController` 语义并做 `HEARD/UNCERTAIN/UNHEARD` 结算；P5 的 `TEST-TTS-004` 仅验证 Provider 驱动播放时前沿单调且不超已 stage（违例=0），不代替 P7 的交付账本验收。
- **P8（Conversation Orchestrator）**：编排层负责把流式 LLM 文本按标点/最小长度切成句段，为每句生成独立 `segment_id` 并调用 `speak({segment_id, revision:1, text, final:true})`（推荐标准用法），段间切换走 session 队列自然衔接；同段未提交改稿用递增 `revision`。
- **P10（Provider Switching）**：实时双引擎切换要求两个真实实现。P5 验收用两个独立 OS 进程 LtVox session 过 `TEST-TTS-007`（Q18 口径）；OQ-12 离线对比若显示 MeloTTS 或未来其他候选更优，可在后续阶段将其封装为第二个 `TTSProvider` 实时实现接入 `TEST-SW-002`。P5 关闭的 OQ-12 TTS 侧仅给出「当前 0.3 阶段声线主选与选型数据结论」。
