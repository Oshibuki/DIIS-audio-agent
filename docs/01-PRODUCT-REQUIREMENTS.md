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
| S4 离线/隐私 | 默认不上传；全本地链路可运行 |

## 功能需求

需求全文与追踪状态见 [需求追踪矩阵](../traceability/REQUIREMENT-TRACEABILITY.md)，该矩阵是需求清单的权威来源。

## 非功能需求

- 资源：voice-runtime 常规峰值 RAM 目标 350 MB（口径见 [ADR-006](../adr/ADR-006-RESOURCE-BUDGET.md)），未实测。
- 时延（**Proposed 目标，非实测**，P6/P12 冻结）：插话检测 p95 ≤ 300 ms；stop accepted p95 ≤ 50 ms；stop accepted→物理静音 p95 ≤ 250 ms。
- 隐私：默认本地；云端上传需逐 Provider 授权。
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

指标：CER（归一化规则须固定并版本化）、首字延迟、最终识别延迟、partial revision 次数、标点 F1、中英混合 CER/WER、TTS 首包延迟、韵律自然度（≥5 人 MOS）、可懂度。录音须取得授权；不下载训练数据。论文与榜单数字不得当作本机实测。
