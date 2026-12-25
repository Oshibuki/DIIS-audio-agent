# 系统架构

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[总体结构](#总体结构) · [双轨路线](#双轨路线) · [模块职责](#模块职责) · [进程边界与 IPC](#进程边界与-ipc) · [数据流与控制流](#数据流与控制流) · [生命周期、重连、隔离](#生命周期重连隔离) · [配置示例](#配置示例)

## 总体结构

```mermaid
flowchart LR
  MIC[麦克风] --> AB[Linux Audio Backend]
  subgraph AW[audio-worker 进程]
    AB --> AEC[AEC Engine] 
    PB[Playback Controller] --> AB
    PB -. reference .-> AEC
  end
  AB --> SPK[扬声器]
  AEC ==>|共享内存| CO
  subgraph RT[voice-runtime 进程（Node.js 22+ / TS）]
    CO[Conversation Orchestrator] --> DL[Delivery Ledger]
    BUS[Event Bus] --- CO
    REG[Registries / Switching / Fallback]
    OBS[Observability] --- RG[Resource Guard]
    CFG[Config Manager + 可移植路径解析]
    CTRL[非语音控制入口：CLI + 127.0.0.1 Web（token）]
    AG[Agent Gateway / Permission]
  end
  CTRL -.受控命令.-> PB
  subgraph ASP[diis-asr-service 独立进程（C++20）]
    SHERPA[sherpa-onnx 流式 Zipformer<br/>单一 sherpa+ORT ABI]
  end
  subgraph TTSP[diis-tts-ltvox-service 独立进程（C++20）]
    LTVT[自有桥接 TU + LtVox 上游<br/>独占全局指针与 arena]
  end
  CO <-->|Route A 控制面| ASR[ASR Adapter]
  ASR <-->|UDS 帧| ASP
  CO <-->|对话请求/流式 token| LLM[OpenAI SSE LLM Adapter]
  LLM <-->|HTTP SSE| MG[Magpie 网关 127.0.0.1:3425<br/>外部进程，上游云端文本模型]
  CO <-->|合成请求/事件| TTS[TTS Adapter]
  TTS <-->|UDS PCM| TTSP
  TTSP -.PCM 流.-> PB
  CO <-->|Route B| RTS[RealtimeSpeechProvider<br/>P9 可选支线]
  AG -->|ACP v1 stdio JSON-RPC| AGP[ACP Agent 子进程组<br/>codex-acp / claude-agent-acp / codebuddy]
  style AGP stroke-dasharray: 5 5
```

## 双轨路线

两条路线共享 Audio Runtime、Orchestrator、Agent Gateway、Observability、Resource Guard 与 Delivery Ledger，可用同一录音夹具回放对比。

- Route A：Audio → AEC → ASR → Orchestrator → LLM → TTS → Playback → Ledger
- Route B：Audio → AEC → RealtimeSpeechProvider → Playback → Ledger

## 模块职责

| 模块 | 职责 | 进程 | 故障处理 |
|---|---|---|---|
| DIIS Core | 启停、依赖装配 | voice-runtime | 启动失败即退出 |
| Linux Audio Backend | PipeWire 适配（C++20 自研，参考 kit 设计但不复制源码；按稳定 `node.name` 绑定） | audio-worker | 热插拔检测→`RECOVERING`→节点重现事件触发重连并 `generation+1`（验收口径 ADR-017） |
| Audio Runtime | 帧、时钟、memfd SPSC 环形缓冲 | audio-worker | 有界，溢出丢最旧并置 `discontinuity` |
| ASR 模型服务客户端/服务端 | 流式 Zipformer partial/final、`prime`/`claim`/`finalize` | `diis-asr-service`（独立 C++ 进程）+ `src/asr/` 客户端 | 单进程固定单一 sherpa/ORT ABI；超时/背压有界 |
| LtVox TTS 模型服务 | `ch8_say_utf8` 16 kHz 流式合成与 `.spk` 音色加载（显式路径 `realpath` 校验） | `diis-tts-ltvox-service`（独立 C++ 进程）+ `src/tts/` 客户端 | 每进程独占 LtVox 全局状态/arena；取消靠 Sink 闭包非零返回；模型初始化失败明确报错退出而非仅 stderr 继续 |
| AEC Engine | 消回声与证据 | audio-worker | DEGRADED→禁自动插话 |
| 四类 Speech Registry | 注册与能力匹配 | voice-runtime | 健康检查、熔断 |
| Conversation Orchestrator | Turn、Context、路由 | voice-runtime | 取消级联 |
| Playback Controller | 唯一写设备、stop 回执 | audio-worker | 独立结算旧事务 |
| Delivery Ledger | 交付状态 | voice-runtime | 追加日志，可恢复结算 |
| Event Bus | 控制面发布订阅 | voice-runtime | 有界；进度类可合并 |
| Observability | 指标、追踪、脱敏日志 | voice-runtime | 丢日志不阻塞音频 |
| Resource Guard | 水位与限载 | voice-runtime | 先拒新 Agent 任务 |
| Configuration Manager | 校验配置与密钥引用 | voice-runtime | 非法配置拒启 |
| Provider Switching Manager | 切换事务 | voice-runtime | 回滚 |
| Fallback Policy Engine | 降级决策 | voice-runtime | 不得静默上云 |
| Agent Gateway | 通用 ACP v1 适配（`AcpAgentBackend`）、任务、权限、非语音审批 | voice-runtime 内模块 + 独立 ACP Agent 子进程组 | 子进程组隔离、最小 env、只回 `allow_once`/`reject_once` |
| 本地非语音控制入口 | 显式停止（`playback.explicit_stop`）与审批决定（`agent.approval_decision`） | voice-runtime（CLI 子命令 + `127.0.0.1` Web HTTP） | 0600 token 文件鉴权，禁监听非回环地址，独立高优先级控制通道 |

## 进程边界与 IPC

见 [ADR-008](../adr/ADR-008-PROCESS-AND-IPC.md) 与 [ADR-011](../adr/ADR-011-AUDIO-WORKER-LANGUAGE-AND-CHOTU-BOUNDARY.md)。进程拓扑在 P1 冻结如下：

| 进程 | 语言/运行时 | 职责与隔离原因 |
|---|---|---|
| `voice-runtime` | TypeScript / Node.js ≥22.12 | DIIS Core、Event Bus、四类 Speech Registry、Orchestrator、Delivery Ledger、Provider Adapter 客户端（ASR/TTS/LLM/Realtime）、Agent Gateway、Configuration Manager、非语音 CLI/Web 控制入口。Mock 阶段允许不含 `audio-worker` 的单进程模式（仅限 CI/契约测试） |
| `diis-audio-worker` | C++20（CMake） | PipeWire 采集与播放、唯一设备写入方 Playback Controller、AEC Engine、Audio Clock 与 memfd ring；崩溃或阻塞不能拖垮 Orchestrator 状态机 |
| `diis-asr-service` | C++20（CMake） | sherpa-onnx 流式 ASR；独立进程隔离模型权重内存（不计入 350 MB PSS）并保证进程内只链接一套自洽 sherpa/ORT（本机并存 ORT 1.21 与 1.32，混链有 ABI 风险） |
| `diis-tts-ltvox-service` | C++20（CMake） | LtVox 上游 `ch8_*` 推理 + DIIS 自有桥接 TU（不复制 kit 无 LICENSE 封装代码）；LtVox 模型 `acoustic`/`vocoder` 为全局指针、`g6_work_arena` 为全局单块缓冲（P0 E4 源码证实同进程不可重入），故**每个 LtVox 实例独占一个 OS 进程**；单实例内部串行处理请求，多音色/并发实例靠多进程隔离 |
| ACP Agent 子进程 | 各 Agent 可执行程序（外部进程） | 通用 ACP v1 stdio 连接；独立进程组、`shell: false`、最小 env 白名单、显式工作目录与超时强杀整组；**Agent 生命周期独立于播放与插话**（ADR-016） |
| Magpie 网关（外部） | 用户自管进程（本机 `127.0.0.1:3425`） | 提供 OpenAI 兼容 HTTP/SSE；P0 采集时未运行，P8 前由用户启动并手动指定模型名；DIIS 只按客户端连接，不自动拉起或杀该进程 |

**控制面与数据面 IPC 规范（冻结）**：
- 控制面：Unix domain socket，报文格式为 **4 字节无符号大端长度 N + N 字节 UTF-8 JSON**，单帧长度上限 `1 MiB`（超限立即断开并报协议错误）；JSON 首握手消息携带 `protocol_version: "0.3"`，不符拒绝连接。socket 所在目录权限 `0700`、socket 文件 `0600`，接受连接后校验 `SO_PEERCRED` 的 `uid` 等于本进程 `uid`（不同 uid 一律拒绝）。
- 数据面：memfd 共享内存 SPSC ring（容量有界，如 5 s capture ring / 2 s playback staging），fd 通过 `SCM_RIGHTS` 随控制消息传递并校验对端权限；帧元数据只传 sample cursor、`generation`、`sequence`、`byte_length` 等整数与 `buffer_ref` 索引，**PCM 字节永不进入 JSON 文本帧**。
- stop / explicit_stop 控制消息带最高通道优先级（独立高优先级 socket 或帧优先级标志，不与 Agent progress 共队列）。
- 模型服务进程内的请求关联：DIIS 侧生成 `request_id`/`utterance_id` 并在自有桥接协议中传递（kit `ltvox_tts.cpp` 忽略 `request_id` 的行为不进入 DIIS 服务协议），服务进程按会话串行执行并强制 `cancel` 优先。

## 数据流与控制流

- 数据面：PCM、AudioFrame、sample cursor、buffer。禁止经 JSON。
- 控制面：Session、Provider、Conversation、Agent、Playback 事件。
- 优先级：stop > 音频 > 识别事件 > Agent 进度。stop 走独立通道，不与进度事件排队。

## 生命周期、重连、隔离

启动顺序：Config → Observability → audio-worker → Registry → Orchestrator → Agent Gateway。关闭反序，先停播并结算 Ledger。
重连：指数退避加抖动，设最大次数，之后交给 Fallback。audio-worker 崩溃：当前播放事务按最后上报前沿结算，其后记 UNCERTAIN。
隔离：Agent 子进程限定工作目录、独立环境变量（不继承语音 Provider 密钥）、cgroup 限额（需权限时须审批）。

## 配置示例

```yaml
# DIIS 0.3 配置示例（所有路径遵循 docs/17 可移植规则；无代码默认模型）
route: cascaded            # cascaded | realtime
providers:
  asr: { type: sherpa-streaming, service_socket: "${DIIS_ROOT}/run/asr.sock", model_dir: "~/.local/share/diis/models/bilingual-zh-en-int8" }
  tts: { type: ltvox-service, service_socket: "${DIIS_ROOT}/run/tts-ltvox.sock",
         voices: { default: { voice_file: "./voices/01.spk", sample_rate: 16000 } } }  # ./ 相对配置文件目录
  llm: { type: openai-compatible, base_url: "http://127.0.0.1:3425/v1", model: null, api_key_ref: null, timeout_ms: 60000 }
       # model 必须手动指定（此处 null 仅示意，实际启动时为空将被 Configuration Manager 拒启）；location 恒为 "cloud"
  realtime: null           # P9 可选；未授权云端音频时不得启用

privacy:
  allow_cloud_audio: false # 硬红线：任何路线不外传音频
  allow_cloud_upload: false # 自动故障降级链禁止自动上云（显式选用 Magpie 主 LLM 的文本授权见 ADR-014）

audio:
  sink_node_name: "alsa_output.pci-0000_03_00.6.analog-stereo"   # 稳定 node.name，非运行时数字 ID（60/61 会随重启变）
  source_node_name: "alsa_input.pci-0000_03_00.6.analog-stereo"
  capture_rate: 16000
  frame_ms: 10
  ring_seconds: 5

bargein: { min_near_end_ms: 150, when_aec_unavailable: explicit_stop_only }

control:                     # ADR-013 非语音控制
  web: { enabled: true, bind: "127.0.0.1", port: 0, token_file: "${DIIS_ROOT}/run/control.token" } # port 0=随机空闲端口，token 0600

agent:                       # ADR-016 通用 ACP Profile 示例
  profiles:
    - id: codex-acp
      command: "codex-acp"
      args: []
      search_path: ["~/.npm-global/bin", "~/.local/bin", "/usr/local/bin", "/usr/bin"]
      workspace_roots: ["${DIIS_ROOT}"]
      model: null            # 不设代码默认值
      max_concurrent_tasks: 1
```
