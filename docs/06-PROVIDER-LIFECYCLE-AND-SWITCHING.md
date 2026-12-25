# Provider 生命周期与切换

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[生命周期](#生命周期) · [十二个问题](#十二个问题) · [切换事务](#切换事务) · [兼容性检查清单](#兼容性检查清单) · [Fallback Policy](#fallback-policy)

## 生命周期

```mermaid
stateDiagram-v2
  REGISTERED --> PROBING
  PROBING --> AVAILABLE
  PROBING --> UNAVAILABLE
  AVAILABLE --> ACTIVE
  ACTIVE --> DRAINING
  DRAINING --> AVAILABLE
  ACTIVE --> CIRCUIT_OPEN: 连续失败
  CIRCUIT_OPEN --> PROBING: 冷却后
```
Registry 只依赖接口与能力声明，不 import 任何厂商 SDK；SDK 只存在于各自 Adapter 包。

## 十二个问题

| # | 问题 | 答案 |
|---|---|---|
| 1 | ASR 如何替换 | utterance 边界；当前 utterance 由旧会话 finalize，或 release 后用预滚缓冲 prime 新会话（二者只取一） |
| 2 | TTS 如何替换 | 分段边界；已提交段播完或停止，新段用新 Provider；格式经重采样统一 |
| 3 | LLM 如何替换 | Turn 边界；在途生成完成或取消 |
| 4 | Realtime 如何替换 | 必须结束 Session 后新建 |
| 5 | 哪些可热切换 | ASR（utterance 间）、TTS（段间）、LLM（Turn 间），前提是能力兼容 |
| 6 | 哪些须结束 Session | Realtime；Route A↔B；protocol_version 变化 |
| 7 | 正在生成的内容 | 未提交：丢弃；已提交：按 Ledger 结算，不重复生成已 HEARD 内容 |
| 8 | 旧 Provider 迟到事件 | 按 epoch 与 provider_instance_id 丢弃并计数 |
| 9 | Context 如何保留 | DIIS 权威 Context（文本+交付标记）重新注入；Provider 私有状态不迁移 |
| 10 | 如何避免双控播放 | 唯一 playback 租约 ownerToken；旧事务 SETTLED 前不授予新租约 |
| 11 | 故障如何降级 | FallbackPolicy 按错误码与链路选择；本地→云默认禁止 |
| 12 | 失败如何回滚 | 提交点前不改 epoch 和路由；失败保留旧 Provider |

## 切换事务

```mermaid
sequenceDiagram
  participant M as SwitchingManager
  participant N as 新 Provider
  participant P as Playback/Ledger
  M->>M: 兼容性检查（能力/语言/格式/隐私）
  M->>N: open + health
  M->>P: 停止旧事务并结算
  M->>M: 提交：epoch+1，路由指向新 Provider
  Note over M: 任一步失败 → ROLLED_BACK
```
安全优先于热切换。无法安全热切换时，明确告知用户，结束当前 Session 再创建新 Session。

## 兼容性检查清单

kind 一致；目标语言在 languages；音频格式可协商或可重采样；所需能力为 `yes`（`unknown` 一律不匹配）；`protocol_version` 相同；local→cloud 有授权（注意区分：用户初始显式配置的 Magpie `location: "cloud"` 属于已授权主配置，但**自动切换/降级**到另一个未显式授权的云端 Provider 必须满足 `allow_cloud_upload: true`）；`local_only` 要求时目标 `location` 必须为 `local`（Magpie 网关恒为 `cloud`，不满足 `local_only`）；context_limit 能容纳摘要后的历史；本机 `MemAvailable` 与资源预算允许新旧短暂并存。

## Fallback Policy

| 触发 | 动作 |
|---|---|
| AUTH / PERMISSION_DENIED | 不重试；切链路下一项或停用 |
| RATE_LIMITED | 退避；超过上限再降级 |
| UNAVAILABLE / TIMEOUT | 重试 1 次后降级 |
| Realtime resume 失败 | 新会话，或降级 Route A（须 Route A 健康且已授权；含音频上传的 Route B↔Route A 切换仍须满足 `allow_cloud_audio` 与云端授权约束） |

**Magpie 主配置说明（ADR-014，P1 复核）**：默认 Route A 主 LLM 配为 Magpie 时，`base_url` 指向本机 `127.0.0.1:3425/v1` 但 `location` 为 `"cloud"`。它是用户显式选定的初始主 Provider；当它发生 `UNAVAILABLE`/`TIMEOUT`（例如 Magpie 进程未启动）时，`FallbackPolicy` 不得在 `allow_cloud_upload: false` 下静默切到另一个云端模型，只能切到链路中已授权且满足条件的本地/回环端点，或如实报错进入降级提示。

示例：[switching](../examples/provider-switching-example.ts)、[fallback](../examples/fallback-policy-example.ts)。
