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
  AEC ==共享内存==> CO
  subgraph RT[voice-runtime 进程]
    CO[Conversation Orchestrator] --> DL[Delivery Ledger]
    BUS[Event Bus] --- CO
    REG[Registries / Switching / Fallback]
    OBS[Observability] --- RG[Resource Guard]
    CFG[Config Manager]
  end
  CO -->|Route A| ASR --> CO
  CO --> LLM --> CO
  CO --> TTS --> PB
  CO <-->|Route B| RTS[RealtimeSpeechProvider]
  CO --> AG[Agent Gateway] --> AGP[agent 子进程/沙箱]
```

## 双轨路线

两条路线共享 Audio Runtime、Orchestrator、Agent Gateway、Observability、Resource Guard 与 Delivery Ledger，可用同一录音夹具回放对比。

- Route A：Audio → AEC → ASR → Orchestrator → LLM → TTS → Playback → Ledger
- Route B：Audio → AEC → RealtimeSpeechProvider → Playback → Ledger

## 模块职责

| 模块 | 职责 | 进程 | 故障处理 |
|---|---|---|---|
| DIIS Core | 启停、依赖装配 | voice-runtime | 启动失败即退出 |
| Linux Audio Backend | PipeWire 适配（可替换） | audio-worker | 热插拔重建并 generation+1 |
| Audio Runtime | 帧、时钟、环形缓冲 | audio-worker | 溢出丢最旧并标记 |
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
| Agent Gateway | 任务、权限、审批 | voice-runtime | 子进程隔离 |

## 进程边界与 IPC

见 [ADR-008](../adr/ADR-008-PROCESS-AND-IPC.md)。voice-runtime（TypeScript/Node）；audio-worker（原生实现，语言在 P3 前定）；本地模型服务与 Agent 各自独立进程。控制面：Unix domain socket，长度前缀 JSON，socket 目录权限 0700，校验 SO_PEERCRED。数据面：memfd 共享内存 SPSC ring，经 SCM_RIGHTS 传递。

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
route: cascaded            # cascaded | realtime
providers: { asr: mock-asr, tts: mock-tts, llm: mock-llm, realtime: null }
privacy: { allow_cloud_audio: false }
audio: { capture_rate: 16000, frame_ms: 10, ring_seconds: 5 }
bargein: { min_near_end_ms: 150, when_aec_unavailable: explicit_stop_only }
```
