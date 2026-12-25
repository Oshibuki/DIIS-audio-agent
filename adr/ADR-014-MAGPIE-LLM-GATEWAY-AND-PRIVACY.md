# ADR-014 LLM 接入本地 Magpie 网关代理与隐私标签

> 文档版本 0.3.0 ｜ 状态：见“状态”节 ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)


## 状态


Accepted（设计评审通过；P1 基线复核通过，已清理 docs/01/03/04/06/12 中全本地 LLM 或本地 location 旧口径；Magpie 进程 P0 采集时未运行，由用户自管并于 P8 前手动指定模型）（日期 2026-12-25）

## 背景


Q4 原设想本地 LLM 优先走 Lemonade 本地推理服务，但项目方反馈 Lemonade 常驻内存占用大、不好用；本机已在运行 Magpie 网关（`127.0.0.1:3425`，提供 OpenAI 兼容 `/v1` 接口），但其上游全是远端云端模型渠道（DeepSeek、混元、GLM 等），本地 Magpie 进程并不在本地做推理。若在 `location` 标 `"local"` 会欺骗能力匹配（`local_only`）与隐私审计。

## 问题


LLMProvider 如何接入 Magpie，又如何保证 `location` 标签、文本上云授权与默认隐私规则一致？

## 决策


1. **协议与端点**：实现一个通用 OpenAI 兼容流式 HTTP/SSE `LLMProvider` Adapter（`schemas/diis-v0.3.schema.ts` 的 `LLMProvider`）。默认 `base_url` 配为 `http://127.0.0.1:3425/v1`（可配置为其他 OpenAI 兼容端点）。本地也**不启动** Lemonade 等常驻本地大模型进程。
2. **能力标签如实声明**：该 Adapter 连接 Magpie 上游时的 `ProviderCapabilities.location` 为 **`"cloud"`**，`resource_profile.needs_network: true`；`streaming`、`cancellation`（基于 `AbortSignal` 断开 SSE）、`partial_results` 按实测标定，`tool_calling` 若未实测可靠则标 `"unknown"` 或 `"no"`。严禁用 `"local"` 标记网关代理以绕过 `local_only` 匹配。
3. **不预设模型**：`model` **不设代码默认值**，必须由用户在配置中手动指定；配置缺失 `model` 时 Configuration Manager 拒绝启动并给出明确错误（符合 `docs/04`「非法配置拒启」）。P10 切换/降级测试用的模型对也由届时手动指定。
4. **凭证与隐私边界**：若 Magpie 端点需要 `Authorization: Bearer`，密钥只从 Secret Service 或 0600 文件引用读取，不进 Git、不进日志。用户在配置中显式选择 Magpie LLM 即构成**文本（ASR 转录与对话上下文）发送至其上游云模型的授权**；`privacy.allow_cloud_audio: false` 与本地 ASR/TTS 保持不变，**音频绝不外发**。自动故障降级（`FallbackPolicy`）到其他云端模型或跨路线降级仍须显式 `allow_cloud_upload` 授权，不得静默降级。

## 替代方案


继续使用 Lemonade 本地 LLM（项目方已否决）；把 Magpie 当 `"local"`（违背诚实能力声明与隐私语义）；在代码里写死一个默认模型（项目方明确要求手动指定）。

## 优点


不增加本机大模型常驻内存；复用用户已配好上游与账号的 Magpie 网关；同一 Adapter 兼顾任意 OpenAI 兼容端点；隐私标签与网络事实完全一致。

## 缺点


Route A 的 LLM 推理依赖外网与 Magpie 上游可用性（断网时 LLM 不可用，需走显式授权的降级或如实报错）；`S4 离线/隐私`场景须使用本地 LLM 配置或声明离线不可用（见 ADR-015 的 `TEST-SEC-002` 口径）。

## 接口影响


不改变 `LLMProvider` 接口签名。配置 schema 中 LLM 项包含 `base_url`、`model`（必填）、`api_key_ref`（可选）、`timeout_ms`；`location` 固定为 `"cloud"`（除非 `base_url` 被显式配到本地推理服务）。

## 迁移策略


P2 用 Mock LLM 固化契约；P8 接真实 Magpie 端点做授权后的连通、延迟与 SSE 取消实测（具体模型届时由项目方手动指定）。

## 验收要求


P8 `TEST-CON-009` 与级联端到端用例；P10 `TEST-SW-001..008`（两个手动指定的模型配置实例切换）；P11 `TEST-SEC-001`、`TEST-SEC-002`（按 ADR-015 修订口径）。
