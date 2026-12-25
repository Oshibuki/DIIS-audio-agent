# ADR-010 目标平台、本地优先与非商业研究范围

> 文档版本 0.3.0 ｜ 状态：见“状态”节 ｜ 更新：2026-12-25 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) · [背景](#背景) · [问题](#问题) · [决策](#决策) · [替代方案](#替代方案) · [优点](#优点) · [缺点](#缺点) · [接口影响](#接口影响) · [迁移策略](#迁移策略) · [验收要求](#验收要求)


## 状态


Accepted（设计评审通过；P1 基线复核通过，USB 热插拔替代验收口径配套见 ADR-017）（日期 2026-12-25）

## 背景


文档仅写「Linux 优先、目标设备」，未指明具体硬件；PRD 同时列出本地（S4）与云端（Route B / Gemini Live）路线，且默认 `allow_cloud_audio=false`。只读调查确认当前开发机为 AMD Ryzen 7 7840HS（Radeon 780M 核显）、Deepin 25（内核 6.18）、PipeWire 1.6.4、可见内存约 12 GiB；HF 缓存已有本地 ASR/TTS/LLM 模型缓存，Lemonade 二进制虽安装但已被 ADR-014 弃用；环境中无 Gemini API Key；`codex` 与 `claude`（Claude Agent SDK 内置）本机已安装（用户确认），但命令路径/软链在沙箱与登录 shell 间可见性不稳定，故调用须用显式配置路径。此外本机 Chotu/LtVox 权重训练语料含 AISHELL-3（CC BY-NC-ND 4.0，禁商用）。

## 问题


0.3 以哪台硬件作为唯一验收目标？云端路线是否必须拿到真实 API 才能放行后续阶段？非商业许可权重可否使用？

## 决策


1. **Target Device**：0.3 的唯一目标设备即本机（7840HS / Deepin 25 / PipeWire 1.6.4）；所有 E4 设备测试在本机执行。测试音频固定绑定物理 HDA source/sink，`rnnoise` filter-chain 虚拟源不作为默认测试输入。USB 声卡热插拔（TEST-AUD-004）依赖用户提供 USB 声卡硬件，缺失时如实记录硬件缺口，不伪造 PASS；无 USB 硬件时的替代验收口径见 [ADR-017](ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md)（Profile V 替代与 Profile U 物理覆盖缺口分离）。
2. **本地优先**：0.3 主路线与默认配置为全本地 Route A（`allow_cloud_audio=false`）。本地 LLM 优先走本机 OpenAI 兼容服务（如 Lemonade）；云端 LLM 仅作逐 Provider 显式授权的可选适配。
3. **Gemini Live（Route B / P9）为可选支线**：照常实现 Adapter 与非云端回放测试，但若届时缺少可用 Key、地区网络或上传授权，真实 API 用例如实标 `BLOCKED`（不标 PASS），按 Roadmap 既有规则经批准以 Mock 进行 P10 并记入偏差表。
4. **非商业研究范围**：0.3 定位为个人/非商业研究项目，允许使用 Chotu/LtVox 及 Zipformer 等含 AISHELL-3（CC BY-NC-ND 4.0）训练成分的权重；风险与 kit 仓库缺 `LICENSE` 文件事实必须写入许可证报告与 `RISK-REGISTER.md`，不得宣称可商用交付。

## 替代方案


指定独立嵌入式目标；强制 Gemini Live 真机 PASS 才放行 P10；全面禁止非商用训练权重。

## 优点


验收目标具体可测；避免 Gemini 配额/地区/费用问题卡死主链路；复用本机已验证的本地模型资产。

## 缺点


0.3 结果不直接证明其他硬件或云端路线达标；Chotu/LtVox 权重结论仅限非商业场景；USB 声卡未到位前 TEST-AUD-004 存在硬件阻塞风险。

## 接口影响


无接口签名变化；`FallbackPolicy` 与 `ProviderCapabilities.local_only` 默认按 `allow_cloud_audio=false` 约束执行。

## 迁移策略


未来更换目标设备或转为商业用途时须新增 ADR 并重做目标设备 E4 基线与许可证审查。

## 验收要求


P0 硬件/许可证报告记录本机明细与许可证证据；P9 验收遵守真实 API `PASS` 或如实 `BLOCKED`；P10 若使用 Mock 须有偏差批准记录。
