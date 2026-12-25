# 产品需求（PRD）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[定位与原则](#定位与原则) · [目标用户与场景](#目标用户与场景) · [功能需求](#功能需求) · [非功能需求](#非功能需求) · [非目标](#非目标) · [中文优先要求](#中文优先要求)

## 定位与原则

DIIS（Device-Independent Intelligent Speech System）是 Linux 优先、设备无关、Provider 可插拔的全双工语音与 Agent 运行时。**DIIS 管理音频、会话、状态、事件、任务和交付；Provider 提供模型能力。**

## 目标用户与场景

| 场景 | 描述 |
|---|---|
| S1 中文语音对话 | 扬声器外放下连续对话，可随时插话 |
| S2 可替换供应商 | 本地与云端 ASR/TTS/LLM/Realtime 按需组合 |
| S3 语音驱动后台 Agent | 语音派发任务，播放结束与否不影响任务 |
| S4 离线/隐私 | 音频默认不上传（`allow_cloud_audio: false`）；默认文本 LLM 经本机 Magpie 网关（上游为云端文本模型，`location: "cloud"`，文本上云规则见 [ADR-014](../adr/ADR-014-MAGPIE-LLM-GATEWAY-AND-PRIVACY.md)）；纯本地离线模式（`local_only` / `offline_local_only`）下 ASR/AEC/TTS 走本地，LLM 须显式配置本地回环推理端点或如实声明离线文本推理不可用（不默认启动 Lemonade，验收口径见 [ADR-015](../adr/ADR-015-SEC-002-PRIVACY-CRITERIA.md)） |

## 功能需求

需求全文与追踪状态见 [需求追踪矩阵](../traceability/REQUIREMENT-TRACEABILITY.md)，该矩阵是需求清单的权威来源。

## 非功能需求

- 资源：`voice-runtime + audio-worker` 的 PSS 合计目标 ≤350 MB（分进程分别列出，模型服务与 Agent 子进程不计入该 350 MB，口径见 [ADR-006](../adr/ADR-006-RESOURCE-BUDGET.md)），未实测。P0 实测本机 Linux 可见内存约 12.45 GiB（780M 核显预留约 3 GiB 后），采集快照 `MemAvailable` 约 5.63 GiB、Swap 已用约 2.1 GiB：并发模型/Agent 准入还须满足 [资源预算](09-RESOURCE-BUDGET-AND-PERFORMANCE.md) 的整机可用内存水位约束（RK-12）。
- 时延（**Proposed 目标，非实测**，P6/P12 冻结）：插话检测 p95 ≤ 300 ms；stop accepted p95 ≤ 50 ms；stop accepted→物理静音 p95 ≤ 250 ms。
- 隐私与上云授权：**音频**默认不上传且自动故障降级禁止上云（`allow_cloud_audio: false`）；**文本 LLM** 默认走 Magpie 网关（`base_url: http://127.0.0.1:3425/v1`，`location: "cloud"`），用户在配置中显式选用 Magpie 即授权 ASR 转写与对话文本发往其已配置云上游（`model` 必填手动指定，无代码默认值）；自动故障降级切换其他云端模型仍须显式 `allow_cloud_upload: true` 授权（ADR-014、ADR-015）。
- 可测试：每条需求有 Test ID 与 Evidence 要求。

## 非目标

不强制任何 Gemini/ASR/TTS/LLM；Agent 不绑定播放生命周期；PCM 不进 JSON Event Bus；不把厂商打断事件当作物理静音；不默认上传音频；不默认启动高风险 Agent；未经批准不下载或训练大模型；未实测指标不写成成绩。

## 中文优先要求

覆盖普通话、中文标点、中英混合、数字读法、专有名词（热词表）、partial revision、中文分段（按 。！？；，及最大字数）、TTS 韵律/语速/停顿、多语言切换、音频-文本时间戳对齐。

### 中文测试集规范

| 子集 | 最少条数（Proposed） | 要点 |
|---|---|---|
| zh-base | 200 | 普通话日常句，≥10 位说话人 |
| zh-num | 50 | 日期、金额、电话、版本号 |
| zh-mix | 50 | 中英混合、缩写 |
| zh-proper | 50 | 人名、地名、技术词 |
| zh-barge | 40 | 播放中插话，含“停”“等一下”等短语 |
| zh-noise | 40 | 3 档 SNR |

指标：CER（归一化规则须固定并版本化）、首字延迟、最终识别延迟、partial revision 次数、标点 F1、中英混合 CER/WER、TTS 首包延迟、韵律自然度（≥5 人 MOS）、可懂度。录音须取得授权；除用户明确授权的本地存量数据集外，未经批准不下载训练数据。论文与榜单数字不得当作本机实测。

**P0 语料盘点修正（2026-12-25，E4）**：本地 Common Voice `test.tsv` 10,626 行中阿拉伯数字 0 行、拉丁词 0 行（含汉字数字 3,538 行），实际解包 `.mp3` 仅 852 条；`clean` 可用 400 wav（267 人）足以支撑 `zh-base` 200 条（≥10 人），`challenge` 100 条中 70 条为 TTS 合成（`zh-noise` 20 条 SNR 5 dB）。因此 `zh-num` 与 `zh-mix` 的来源（受控文本筛选+TTS/授权真人补录，或解包本地 `zh-CN_test_*.tar` 复核）须在 P4 入口单独裁决报批，不得默认声称现成 50 条齐备（RK-11）。

**用户授权补充语料**：`/home/chjlxxc/Music/Genshin7.0_CN/中文 - Chinese`（193,353 对 wav+lab，48 kHz 为主）已由用户在 P0 明确授权可用于训练（EV-P0-007）。仅限**本机本地非商业训练与研究评测**：可用于 P4 ASR 领域适配、`zh-proper` 真人专有名词补充（清洗筛选），以及 P5+ 可训练神经 TTS 候选微调语料（固定权重 LtVox 不假定可重训）。强制剔除含 `{...}` 占位符（抽样约 8.7%）或 `#` 前缀的样本，立体声下混并重采样；原始音频、切片、特征与微调权重一律**不入 git、不上传云端（Magpie/Gemini）、不公开分发或商用**（合规风险见 `lifecycle/P0/RISK-REGISTER.md` RK-19 与 `evidence/p0/03` 报告）。
