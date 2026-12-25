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

ASR 服务、TTS 服务、LLM 服务、Gemini Live 客户端（若独立进程）、Agent 子进程、Audio Worker。模型服务不计入 350 MB。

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

水位 300 MB：拒绝新 Agent 任务、降日志级别；350 MB：拒绝新会话并告警。音频与 stop 路径优先级最高。

## 时延测量

用同一单调时钟打点：用户起声（夹具标注）、检测、stop accepted、物理静音（外部回采通道录音）。
