# P0 初始风险登记

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[风险](#风险)

## 风险

| ID | 风险 | 可能性 | 影响 | 缓解 | 状态 |
|---|---|---|---|---|---|
| RK-01 | 目标设备 AEC 效果不足，插话不可用 | 中 | 高 | 早期 POC；explicit_stop_only | Open |
| RK-02 | Gemini 模型/接口变更 | 高 | 中 | Adapter 隔离；P9 复查 | Open |
| RK-03 | 350 MB 超预算（Node 基线加 AEC） | 中 | 中 | 早测 PSS | Open |
| RK-04 | 模型或 Chotu 许可证不允许预期用途（LtVox/Zipformer 训练语料含 AISHELL-3 CC BY-NC-ND 4.0；kit 仓库缺 LICENSE 文件） | 高 | 高 | 限定非商业研究范围（ADR-010）；P0 许可证报告逐项核验并写明不可商用交付 | Open |
| RK-05 | 语音触发危险 Agent 操作 | 中 | 高 | 默认拒绝；非语音审批 | Open |
| RK-06 | 音频意外上传 | 低 | 高 | 默认关闭；TEST-SEC-002 | Open |
| RK-07 | 设备播放位置不准致 HEARD 高估 | 中 | 中 | 不确定裕量与回采校验 | Open |
| RK-08 | 云端地区、费用或条款限制 | 中 | 中 | 本地链路兜底 | Open |
| RK-09 | Magpie 上游为云端模型：文本转录出域与断网/上游故障导致 LLM 不可用；模型误配或误报 local 标签 | 中 | 高 | location 如实标 cloud、音频不外发（ADR-014）、`model` 手动指定缺失拒启、TEST-SEC-002 双 profile（ADR-015） | Open |
| RK-10 | ACP 桥接器跨版本权限/取消语义漂移；跨用户路径配置错误导致启动失败或越权 | 中 | 高 | 预置 Profile 实测验收；权限只回 once 且 DIIS 裁决（ADR-016）；可移植路径解析单测与 `realpath` 校验 | Open |
