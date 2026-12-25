# 研究结论与架构决策

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[外部研究](#外部研究) · [决策摘要](#决策摘要) · [需求中发现的冲突](#需求中发现的冲突)

查询日期：2026-12-25。验证状态均为“文档查阅”（E1），没有任何一项在目标设备或真实 API 上验证。

## 外部研究

| ID | 结论（转述） | 来源 | 适用 | 状态 |
|---|---|---|---|---|
| R-01 | PipeWire echo-cancel 模块创建虚拟 source/sink，默认用 WebRTC AEC，支持 monitor.mode | https://manpages.ubuntu.com/manpages/noble/man7/libpipewire-module-echo-cancel.7.html | noble 包版本 1.0.5 | E1 |
| R-02 | Claude Agent SDK 权限按 hooks、deny、ask、mode、allow、canUseTool 顺序求值；allow 项和 bypassPermissions 会绕过回调 | https://code.claude.com/docs/en/agent-sdk/permissions | 查询时版本 | E1 |
| R-03 | Codex app-server 使用 JSON-RPC（默认 stdio JSONL），命令与文件变更审批由服务端发起请求，支持 turn/interrupt，可按版本生成 Schema；WebSocket 传输标为实验性 | https://developers.openai.com/de-DE/docs/app-server | 按安装版本 | E1 |
| R-04 | FunASR 工具包为 MIT，但模型权重许可独立于工具包；提供 Paraformer-zh-streaming（zh/en） | https://github.com/modelscope/FunASR ，https://pypi.org/project/funasr/ | 查询时版本 | E1 |
| R-05 | Whisper 代码与模型为 MIT（FunASR 页面对比表声明，须回到 openai/whisper 仓库复核） | https://github.com/modelscope/FunASR | — | E1 二手 |

Gemini 相关研究见 [Gemini Live Adapter](07-GEMINI-LIVE-ADAPTER.md)。**P0 只读调查已补齐本地仓库与依赖事实（2026-12-25，E4）**：Chotu kit 仓库根目录无 `LICENSE` 文件（默认保留所有权利，DIIS 不复制其源码、不修改其仓库），其 `ports.hpp` 的 `AsrPort` 为整段 `transcribe` 接口而非流式 partial 接口；LtVox TTS 源自 Apache-2.0 上游 `ltvox-esp32c3`（pin commit `811d669b07eebcf96c9ad2b72fa022823eeef1c5`），16 kHz 单声道 PCM 流式回调但模型全局指针/arena 同进程不可重入；CosyVoice 未在本机形成可用模型或依赖基线（P0 未采用，非主候选）。详见 `evidence/p0/02`、`evidence/p0/03` 报告。R-01 中 PipeWire 包版本 `1.0.5` 仅为外部 manpage 来源版本，目标机实测为 PipeWire 1.6.4（自带 `libpipewire-module-echo-cancel` 运行库，P0 E4）。

## 决策摘要

全部 ADR 见 [ADR 索引](../adr/ADR-INDEX.md)。P1 审查裁决结论（随 P1 门禁签字确认）：ADR-001～006、008～016 均 Accepted 并完成基线复核（其中 ADR-004 规则 Accepted、AEC 具体引擎选型为已裁决的非阻塞延期项，留 P6 POC 终裁）；ADR-007 维持 Proposed 原则方向，已明确延期至 P9 入口复查官方资料后终裁（非 P1 阻塞项）；ADR-017 经 P1 审查采纳 Profile U/V 分离口径（自 P1 门禁人工签字生效）。

## 需求中发现的冲突

| # | 冲突 | 处理 |
|---|---|---|
| C-1 | 350 MB 只算编排服务且 Audio Worker 单独统计，但预算表含音频缓冲与 AEC/DSP | ADR-006：合计口径验收 |
| C-2 | 路线图没有接入真实 LLMProvider 的阶段 | ADR-009：并入 P8 |
| C-3 | P6 保护性插话依赖停止播放，但 Playback Controller 在 P7 | ADR-009：P6 实现最小 stop 路径 |
| C-4 | 早期 PRD S4「全本地链路」与默认 LLM 走 Magpie 云端上游冲突，且「默认不上传」未区分音频与文本 | ADR-014/ADR-015：音频不上传为硬红线，Magpie 文本上云如实标 `location: "cloud"` 并区分初始显式选用与自动降级授权，Profile A/B 分别验收 |
| C-5 | `TEST-AUD-004` 原要求物理 USB 声卡拔插 10 次，但本机确认无 USB 声卡硬件 | ADR-017：Profile U（物理 USB）延期记 `NOT COVERED` 不伪造 PASS，Profile V（专用 PipeWire 虚拟节点断连重建）作为本机替代判据（随 P1 门禁签字生效） |
