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

Gemini 相关研究见 [Gemini Live Adapter](07-GEMINI-LIVE-ADAPTER.md)。CosyVoice 许可证、Chotu 仓库接口与许可证未调查（见 OQ）。

## 决策摘要

全部 ADR 见 [ADR 索引](../adr/ADR-INDEX.md)。ADR 状态为 Proposed 的项需要在 P1 架构审查中由项目负责人接受或否决；本文档包不代替该审查。

## 需求中发现的冲突

| # | 冲突 | 处理 |
|---|---|---|
| C-1 | 350 MB 只算编排服务且 Audio Worker 单独统计，但预算表含音频缓冲与 AEC/DSP | ADR-006：合计口径验收 |
| C-2 | 路线图没有接入真实 LLMProvider 的阶段 | ADR-009：并入 P8 |
| C-3 | P6 保护性插话依赖停止播放，但 Playback Controller 在 P7 | ADR-009：P6 实现最小 stop 路径 |
