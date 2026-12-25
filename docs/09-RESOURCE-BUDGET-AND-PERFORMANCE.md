# 资源预算与性能

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[预算（目标，非实测）](#预算目标非实测) · [单独统计](#单独统计) · [测量方法](#测量方法) · [队列上限（初值）](#队列上限初值) · [过载保护](#过载保护) · [时延测量](#时延测量)

## 预算（目标，非实测）

| 模块 | RAM |
|---|---:|
| Orchestrator / Runtime | 90 MB |
| 音频队列与缓冲 | 35 MB |
| 状态、事件与日志 | 25 MB |
| IPC 与序列化 | 25 MB |
| AEC Wrapper / DSP | 70 MB |
| 余量 | 105 MB |
| 合计 | 350 MB |

口径见 [ADR-006](../adr/ADR-006-RESOURCE-BUDGET.md)：以 voice-runtime 与 audio-worker 的 PSS 合计验收，同时分别列出。

## 单独统计

单独统计清单：独立 `diis-asr-service` 进程（sherpa+ORT 与模型权重）、独立 `diis-tts-ltvox-service` 进程（LtVox 模型 blob）、本地回环 LLM 服务（若用户自行配置；默认 Magpie 上游推理在远端云端，本机 Magpie 网关进程本身属外部进程另列观测）、Gemini Live 网络客户端（若独立进程）、ACP Agent 子进程组（`codex-acp`/`claude-agent-acp`/`codebuddy` 及其子进程）。**注意修正**：`audio-worker` 已纳入上方 350 MB PSS 合计（ADR-006），不再重复列入「不计入」清单；模型服务进程与 Agent 子进程**不计入 350 MB**，但必须纳入下方整机准入水位与单项 RSS 报告。

## 测量方法

每 1 s 读取 `/proc/<pid>/smaps_rollup`（Pss、Rss），按进程树记录；CPU 读 `/proc/<pid>/stat`；同时记录内核、包版本、配置哈希。

| 场景 | 时长 | 观测 |
|---|---|---|
| 启动峰值 | 启动至就绪 | max PSS |
| 稳态 | 10 min | 中位与 p95 |
| Soak 30 / 60 min | 30 / 60 min | 斜率 |
| ASR+AEC+TTS 并发 | 10 min | 峰值、xrun |
| Agent 输出洪峰 | 1 万事件 | 丢弃计数、stop 时延 |
| 队列满载 | 注入慢消费者 | 内存有界 |
| Provider 重连 | 100 次 | FD 与内存回落 |

泄漏判据（Proposed）：热身 5 min 后 PSS 线性斜率 ≤ 0.1 MB/min 且 FD 数不增长。

## 队列上限（初值）

| 队列 | 上限 | 溢出策略 |
|---|---|---|
| capture ring | 5 s | 丢最旧，discontinuity |
| ASR 输入 | 500 帧 | backpressure |
| playback staging | 2 s | 阻塞生产者 |
| 控制事件 | 1024 | 进度合并；关键事件独立队列 |
| 日志 | 4096 | 丢弃并计数 |

## 过载保护

进程合计 PSS 水位（ADR-006 口径）：`voice-runtime + audio-worker` 合计 PSS 达 300 MB 时拒绝新 Agent 任务并降日志级别；达 350 MB 时拒绝新会话并告警。

整机内存准入水位（P1 新增，应对 P0 实测 RK-12）：P0 实测本机标称 16 GB 内存扣除 780M 核显约 3 GiB 预分配后 Linux `MemTotal` 仅约 **12.45 GiB**，采集快照 `MemAvailable` 约 **5.63 GiB**、`Swap` 16 GiB 已用约 **2.1 GiB**。因此 Resource Guard 在启动独立模型服务或 ACP Agent 子进程前还须读取 `/proc/meminfo` 的 `MemAvailable`：当 `MemAvailable < 1.5 GiB`（初值，P12 实测校准）时拒绝拉起新的重型模型进程或并发 Agent 会话并返回 `OVERLOADED`，优先保护既有音频采集与 stop 路径不触发换页抖动。音频与 stop 路径永远优先级最高。

## 时延测量

用同一单调时钟打点：用户起声（夹具标注）、检测、stop accepted、物理静音（外部回采通道录音）。
