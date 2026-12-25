# ADR-011 audio-worker 语言与 Chotu 外部适配边界（OQ-10）

> 文档版本 0.3.0 ｜ 状态：见“状态”节 ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)


## 状态


Accepted（设计评审通过；P1 基线复核通过，已按 P0 源码审计细化第 3 条为「仅编译 LtVox Apache-2.0 上游源码 + DIIS 自有桥接 TU」）（日期 2026-12-25）

## 背景


ADR-008 规定进程隔离但将 `audio-worker` 具体语言留待后续确定。只读审计发现 `/home/chjlxxc/CodeBuddy/chotu-cn-coding-agent-kit`（remote `Oshibuki/chotu-tts-audio-agent`）并非 CosyVoice 服务，而是 LtVox（衍生自 Chotu-TTS-v0.3）的 x86 C++ 定点移植：约 1.04 MB INT8 权重、3 音色、16 kHz 单声道 12.5 ms 流式回调、实测 RTF 0.02、峰值 RSS <9 MB、支持回调中止与取消。该仓库还包含 PipeWire/ALSA/Pulse 音频后端、sherpa-onnx ASR/KWS/VAD 封装与云端 LLM 客户端，但无 AEC，且仓库根目录无 `LICENSE` 文件，其整体进程 `resident_loop` 不满足 DIIS 的账本与契约边界。

## 问题


`audio-worker` 用什么语言？DIIS 如何接入 Chotu 与本地 ASR 而不破坏「不改其仓库」、350 MB PSS 口径与 DIIS 核心契约？

## 决策


1. **语言**：`voice-runtime` 使用 TypeScript / Node.js 22+（复用 `schemas/diis-v0.3.schema.ts` 与 `examples/` Mock）；`audio-worker` 使用 **C++20（CMake）** 原生实现，负责 PipeWire 采集与播放、Playback Controller、AEC、ring buffer 与 Audio Clock。本 ADR 解决 OQ-10 并补充 ADR-008 的进程拓扑。
2. **IPC**：遵循 ADR-008——控制面 Unix domain socket（长度前缀 JSON、0700、SO_PEERCRED），数据面 memfd SPSC ring 经 SCM_RIGHTS 传 fd；PCM 永不进入 JSON 总线。
3. **Chotu 边界**：绝不修改 Chotu 仓库，也不整体驱动其 `resident_loop`。P5 在 DIIS 侧实现薄外部适配层，将 LtVox TTS 作为**独立本地模型服务进程**运行：P1 基线复核进一步明确——该进程使用 DIIS 在 `native/services/tts-ltvox/` 编写的**自有桥接 TU**（显式可配置 `.spk` 路径并 `realpath` 校验），**只编译 Apache-2.0 LtVox 上游源码**（pin commit `811d669b07eebcf96c9ad2b72fa022823eeef1c5`）并调用 `ch8_say_utf8` 等接口，**不复制或链接 Chotu kit 的 `ltvox_tts.cpp`/`g6_bridge.cpp` 等无 LICENSE 封装代码**（P0 源码审计证实其忽略 `request_id`、硬编码 `/home/chjlxxc` 路径、全局 arena 无锁且音色加载失败仅打印 stderr 不终止），通过 DIIS 自己的 `TTSProvider` 进程协议与 voice-runtime 通信。每个 LtVox 模型实例独占一个 OS 进程以隔离全局指针与 arena。这样模型内存不计入 `audio-worker` 350 MB PSS 合计，且取消语义独立。
4. **代码参考而非无许可拷贝**：Chotu kit 的音频后端与 sherpa 封装仅作设计参考，不整段复制无 LICENSE 文件的 kit 代码；LtVox TTS 链接所依赖的上游 Apache-2.0 代码须在许可证报告中固定来源与版本。`audio-worker` 自研 PipeWire 层。

## 替代方案


Rust `audio-worker`（pipewire-rs + 多处 C/C++ FFI）；单进程 Node addon 内嵌所有模型；通过 shell 调用 Chotu 现有 `resident_loop` 整体进程。

## 优点


直连 PipeWire、WebRTC 系 AEC 接口与 LtVox C/C++ 接口，无跨语言 FFI 摩擦；独立模型进程符合架构图与 ADR-006 预算隔离，崩溃不拖垮音频采集。

## 缺点


C++ 音频实时代码与进程间 IPC 需自行编写与压测；模型独立进程带来额外一次 IPC 转发（需满足段级首包与取消时延目标）。

## 接口影响


对外 `TTSProvider` / `AudioSource` / `PlaybackController` 契约不变；Adapter 在 `audio-worker`（或独立桥接进程）内将 PCM chunk 映射为 `TtsEvent`（16 kHz → 目标采样率重采样），取消后保证零后续事件。

## 迁移策略


Mock 阶段 `voice-runtime` 可先单进程运行；接入真实音频与 TTS 时按 ADR-008 拆进程，契约测试套件对 Mock 与真实 Adapter 同一套运行。

## 验收要求


P3 TEST-AUD-001..006；P5 TEST-TTS-001..007（含取消后零事件）；P12 TEST-RES-001..007（核对 PSS 口径）。
