# 验收测试规范

> 文档版本 0.6.2 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[通用约定](#通用约定) · [Contract](#contract) · [Audio](#audio) · [ASR](#asr) · [TTS](#tts) · [Barge-in](#barge-in) · [Delivery](#delivery) · [Gemini](#gemini) · [Provider Switching](#provider-switching) · [Agent](#agent) · [Resource](#resource) · [Security](#security)

状态只能是 PLANNED、NOT RUN、BLOCKED、FAIL、PASS。当前 **P2 `TEST-CON-001..008` 已 PASS（E3 自动化测试，证据见 EV-CON-004..011）**；P3 `TEST-AUD-001..006` 已全部 PASS（`TEST-AUD-004` 按 ADR-017 Profile V 判 PASS，`Profile U physical USB: NOT COVERED`，证据见 EV-AUD-001..006）；P4-V2 的 `TEST-ASR-005`/`TEST-ASR-007`/`TEST-ASR-008` 已 PASS（E3，证据见 EV-ASR-005/007/008）；P4-V3 的 `TEST-ASR-006` 已 PASS（E3，证据见 EV-ASR-006）；P4-V9 的 `TEST-ASR-001`/`002`/`003`/`009` 已 PASS（E4，证据见 EV-ASR-011/012/013/015），`TEST-ASR-004` 按 DEC-P4-015 修订口径（首字不劣化：有/无 prime 30/30 final 与 partial 一致、delta=0）判 **PASS**（E4，EV-ASR-014；原字面口径首字一致率 0.600 的 FAIL 事实与根因留痕）；**P5（TTS Provider）七项全 PASS（#68 全量回归后口径）**：`TEST-TTS-001`/`002`/`004`/`006`/`007` 已 PASS（E4 目标机实测，证据见 EV-TTS-003/005/006/004/007；001 阈值 p95≤1.0 s 正式跑分前按 DEC-P5-005/007 一次性窗口冻结；002/004 按 DEC-P5-004 修订口径；007 按 P0-1 设备写出时刻口径重跑，DEC-P5-008）；`TEST-TTS-003`（P5-V2 #57：ctest `diis_tts_tests` 段队列/revision 6 例 + 契约 `tts-conformance.ts` 五例 Mock/真实双路径 + `tts-real-service.test.ts` 真实裸控制面 revision 窗口，证据 [EV-TTS-010](../evidence/tts/EV-TTS-010.md)）与 `TEST-TTS-005`（P5-V3 #58：ctest 取消与 `-15` 三态 9 例 + 契约双路径三例与真实侧五例，`FakeTtsEngine` 注入停驻把「Sink 回调返回 vs `cancel()`」的交错窗口变成可控窗口，证据 [EV-TTS-009](../evidence/tts/EV-TTS-009.md)）已 PASS（E3 自动化，`设备测试要求` 不要求，判据记录见 `lifecycle/P5/03-TEST-REPORT.md`）；P5 门禁送签中（[05-PHASE-ACCEPTANCE.md](../lifecycle/P5/05-PHASE-ACCEPTANCE.md)，Pending）；P6–P13 全部为 PLANNED。P4-V3 的引擎崩溃重连仅有行为断言补充（EV-ASR-006-RECOVERY），**不冒充任何 TEST 通过**。Mock 冒烟（SMOKE-*）不计入验收。阈值标 Proposed 的须在对应阶段实测前冻结；冻结后如需修订，须项目负责人签字并记入阶段 DEC 留痕（如 `TEST-ASR-004` 的 DEC-P4-015），不得为实现通过而自行放宽。

## 通用约定

环境：阶段报告须记录硬件、内核、包版本、配置哈希、夹具版本。Evidence ID 格式 `EV-<域>-<序号>`。设备项须 E4。

## Contract

### TEST-CON-001 Provider Interface 一致性

| 项 | 内容 |
|---|---|
| 目标 | Provider Interface 一致性 |
| 前置条件 | Mock 已构建 |
| 环境 | CI/开发机（P2） |
| 操作步骤 | 对每类 Provider 跑统一套件 |
| 预期结果 | 方法与事件符合类型 |
| 量化通过条件 | tsc 0 错误，套件 100% 通过 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS |
| Evidence ID | EV-CON-004 |

### TEST-CON-002 Event Envelope

| 项 | 内容 |
|---|---|
| 目标 | Event Envelope |
| 前置条件 | Schema 可加载 |
| 环境 | CI/开发机（P2） |
| 操作步骤 | 校验合法与缺字段样本 |
| 预期结果 | 合法通过、非法拒绝 |
| 量化通过条件 | 每个必填字段缺失各被拒 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS |
| Evidence ID | EV-CON-005 |

### TEST-CON-003 Idempotency

| 项 | 内容 |
|---|---|
| 目标 | Idempotency |
| 前置条件 | 事件与任务通道就绪 |
| 环境 | CI/开发机（P2） |
| 操作步骤 | 重复投递同 event_id；重复 create、cancel、settle |
| 预期结果 | 副作用仅一次 |
| 量化通过条件 | 重复 100 次副作用计数=1 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS |
| Evidence ID | EV-CON-006 |

### TEST-CON-004 Generation 隔离

| 项 | 内容 |
|---|---|
| 目标 | Generation 隔离 |
| 前置条件 | 有 generation 字段 |
| 环境 | CI/开发机（P2） |
| 操作步骤 | 投递旧 generation 帧与证据 |
| 预期结果 | 拒绝 |
| 量化通过条件 | 旧数据接受数=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS |
| Evidence ID | EV-CON-007 |

### TEST-CON-005 Epoch fencing

| 项 | 内容 |
|---|---|
| 目标 | Epoch fencing |
| 前置条件 | 会话已切换 epoch |
| 环境 | CI/开发机（P2） |
| 操作步骤 | 投递旧 epoch 事件 |
| 预期结果 | 丢弃并计数 |
| 量化通过条件 | 状态变化=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS |
| Evidence ID | EV-CON-008 |

### TEST-CON-006 Session Lifecycle

| 项 | 内容 |
|---|---|
| 目标 | Session Lifecycle |
| 前置条件 | Mock 会话 |
| 环境 | CI/开发机（P2） |
| 操作步骤 | 遍历合法与非法转换 |
| 预期结果 | 非法被拒 |
| 量化通过条件 | 状态机表覆盖 100% |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS |
| Evidence ID | EV-CON-009 |

### TEST-CON-007 Cancellation

| 项 | 内容 |
|---|---|
| 目标 | Cancellation |
| 前置条件 | 流进行中 |
| 环境 | CI/开发机（P2） |
| 操作步骤 | cancel 后继续注入 |
| 预期结果 | 零后续事件且幂等 |
| 量化通过条件 | 后续事件=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS |
| Evidence ID | EV-CON-010 |

### TEST-CON-008 Capability Negotiation

| 项 | 内容 |
|---|---|
| 目标 | Capability Negotiation |
| 前置条件 | 注册多个 Provider |
| 环境 | CI/开发机（P2） |
| 操作步骤 | 按需求匹配，含 unknown |
| 预期结果 | unknown 不匹配 |
| 量化通过条件 | 结果与期望集合一致 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS |
| Evidence ID | EV-CON-011 |

### TEST-CON-009 Context 只记录交付内容

| 项 | 内容 |
|---|---|
| 目标 | Context 只记录交付内容 |
| 前置条件 | 级联链路 |
| 环境 | CI/开发机（P8） |
| 操作步骤 | 中途打断后检查 Context |
| 预期结果 | UNHEARD 不入历史 |
| 量化通过条件 | UNHEARD 条目=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

## Audio

### TEST-AUD-001 连续采集 30 分钟

| 项 | 内容 |
|---|---|
| 目标 | 连续采集 30 分钟 |
| 前置条件 | 目标设备 |
| 环境 | 目标设备（P3） |
| 操作步骤 | 采集并记录帧 |
| 预期结果 | 无缺口或缺口被标记 |
| 量化通过条件 | 未标记缺口=0，xrun 如实记录 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E4） |
| Evidence ID | EV-AUD-001 |

### TEST-AUD-002 Sample Cursor 单调

| 项 | 内容 |
|---|---|
| 目标 | Sample Cursor 单调 |
| 前置条件 | 采集中 |
| 环境 | 目标设备（P3） |
| 操作步骤 | 检查 start/end |
| 预期结果 | 单调且连续 |
| 量化通过条件 | 违例=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E4） |
| Evidence ID | EV-AUD-002 |

### TEST-AUD-003 Discontinuity

| 项 | 内容 |
|---|---|
| 目标 | Discontinuity |
| 前置条件 | 注入慢消费者 |
| 环境 | CI/开发机（P3） |
| 操作步骤 | 阻塞 3 s 后恢复 |
| 预期结果 | 下一帧置标记 |
| 量化通过条件 | 每次缺口均标记 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS（E3） |
| Evidence ID | EV-AUD-003 |

### TEST-AUD-004 Hotplug

| 项 | 内容 |
|---|---|
| 目标 | Hotplug |
| 前置条件 | 按 [ADR-017](../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) 分 Profile：Profile U=物理 USB 声卡；Profile V=本机无 USB 声卡时，创建测试专用 PipeWire 虚拟节点 `diis-aud004-vsink`（严禁触碰默认物理 Sink 60/Source 61、RNNoise 节点与系统服务，若改默认路由须快照并在测试后恢复） |
| 环境 | 目标设备（P3） |
| 操作步骤 | Profile U：真实物理拔插 USB 声卡 10 次；Profile V：连续 10 个循环销毁专用虚拟节点 → 保持缺席 ≥2 s → 同名同参数重建 |
| 预期结果 | 断连被检测并标记不连续/generation 递增，旧代帧被拒绝，进程不崩溃；无需人工干预自动恢复 |
| 量化通过条件 | 10/10 恢复且单次 ≤5 s；旧代帧隔离违例=0；非预期崩溃=0；测试后默认路由与快照一致且残留测试节点/模块=0。Profile V 通过须标注 `PASS (Profile V per ADR-017)` 及 `Profile U physical USB: NOT COVERED` |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | Profile U 必须（E4 物理 USB）；Profile V 为本机 PipeWire 实测（E4 本机证据，属虚拟节点级覆盖） |
| 结果状态 | PASS (Profile V per ADR-017)；Profile U physical USB: NOT COVERED |
| Evidence ID | EV-AUD-004 |

### TEST-AUD-005 Generation 递增

| 项 | 内容 |
|---|---|
| 目标 | Generation 递增 |
| 前置条件 | 可换设备 |
| 环境 | 目标设备（P3） |
| 操作步骤 | 切换设备与格式 |
| 预期结果 | generation+1 |
| 量化通过条件 | 每次切换递增且旧帧拒绝 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E3 佐证 + E4 本机 Profile V per ADR-017；Profile U physical USB: NOT COVERED） |
| Evidence ID | EV-AUD-005 |

### TEST-AUD-006 Bounded Queue

| 项 | 内容 |
|---|---|
| 目标 | Bounded Queue |
| 前置条件 | 压测桩 |
| 环境 | CI/开发机（P3） |
| 操作步骤 | 生产快于消费 |
| 预期结果 | 内存有界 |
| 量化通过条件 | 队列长度≤上限，PSS 增量≤5 MB |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS（E3） |
| Evidence ID | EV-AUD-006 |

## ASR

归一化与指标口径冻结在 [docs/19](19-CHINESE-ASR-TEST-SPEC.md)，脚本实现为 `scripts/acceptance/asr_normalize.py` 与 `scripts/acceptance/asr_metrics.py`（映射见 docs/19「脚本实现映射」）。ASR 的 CER、首字延迟、首字不劣化与模型首字准确率（观察项）只在目标机（E4）产生，沙箱 E3 不得冒充。

### TEST-ASR-001 Partial

| 项 | 内容 |
|---|---|
| 目标 | Partial |
| 前置条件 | 中文夹具 |
| 环境 | 目标设备（P4） |
| 操作步骤 | 流式输入 |
| 预期结果 | 产生 partial |
| 量化通过条件 | 每条长句≥1 个 partial，记录首字延迟 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E4，P4-V9 #51；realtime 长句 10/10 ≥1 partial 并记录首字延迟 p50 1694 ms / p95 2013.65 ms；离线全量 346/350，4 条低能量/长静音异常已披露） |
| Evidence ID | [EV-ASR-011](../evidence/asr/EV-ASR-011.md) |

### TEST-ASR-002 Final

| 项 | 内容 |
|---|---|
| 目标 | Final |
| 前置条件 | 中文夹具 |
| 环境 | 目标设备（P4） |
| 操作步骤 | 输入后静音 |
| 预期结果 | 唯一 final |
| 量化通过条件 | 每 utterance 终态事件=1（endpoint 正常 final 与 finalize 兜底双轨竞争后恰一个，迟到 finalize 幂等不产第二 final；正常完成时 final=1、error=0），记录 CER |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E4，P4-V9 #51；350/350 终态唯一=1、final=1、error=0、超时 0；四子集 CER：zh-base 0.21017 / zh-num 0.13035 / zh-mix 0.33671 / zh-proper 0.33937） |
| Evidence ID | [EV-ASR-012](../evidence/asr/EV-ASR-012.md) |

### TEST-ASR-003 Streaming

| 项 | 内容 |
|---|---|
| 目标 | Streaming |
| 前置条件 | 长音频 |
| 环境 | 目标设备（P4） |
| 操作步骤 | 10 ms 帧实时喂入 |
| 预期结果 | 不需整段 |
| 量化通过条件 | 首 partial 早于音频结束 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E4，P4-V9 #51；realtime 10 ms 帧喂入长句 10/10 首 partial 早于音频结束） |
| Evidence ID | [EV-ASR-013](../evidence/asr/EV-ASR-013.md) |

### TEST-ASR-004 Prime 预滚

| 项 | 内容 |
|---|---|
| 目标 | Prime 预滚 |
| 前置条件 | 预滚缓冲 |
| 环境 | 目标设备（P4） |
| 操作步骤 | 起声后 prime 再 push |
| 预期结果 | 首字不丢 |
| 量化通过条件 | 首字不劣化：同一批 clip 跑「有 prime」与「无 prime」两遍，两遍 final/partial 逐条一致且首字一致数 delta ≥ 0（DEC-P4-015 修订，2026-12-25 批准）；模型首字准确率作为观察项单报，不设通过线 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | **PASS**（E4，P4-V9 #51；按 DEC-P4-015 修订口径：有/无 prime 30/30 final 文本与 partial 数完全一致、delta=0.000 ≥ 0，首字帧经 `replay_pre_roll()` 完整回放。原字面口径「首字一致率 ≥95%」实测 0.600 的 FAIL 与根因——模型同音字识别误差、非 prime 丢字——在 [EV-ASR-014](../evidence/asr/EV-ASR-014.md) 留痕） |
| Evidence ID | [EV-ASR-014](../evidence/asr/EV-ASR-014.md) |

### TEST-ASR-005 Claim 归属

| 项 | 内容 |
|---|---|
| 目标 | Claim 归属 |
| 前置条件 | 两 utterance |
| 环境 | CI/开发机（P4） |
| 操作步骤 | 依次 claim |
| 预期结果 | 事件归属正确 |
| 量化通过条件 | 串扰=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS（E3，CI；P4-V2 #46） |
| Evidence ID | [EV-ASR-005](../evidence/asr/EV-ASR-005.md) |

### TEST-ASR-006 Finalize 超时

| 项 | 内容 |
|---|---|
| 目标 | Finalize 超时 |
| 前置条件 | `diis-asr-service --no-final`（注入永不产出 final 的引擎） |
| 环境 | CI/开发机（P4-V3，E3 进程边界） |
| 操作步骤 | claim → push → finalize，等待事件流终止 |
| 预期结果 | 3 s±0.5 s 内返回 `TIMEOUT` error；无迟到 final；该 utterance 恰有一个 final 或一个 error |
| 量化通过条件 | 3 s±0.5 s 返回；terminal 事件数 = 1；final 数 = 0 |
| 自动化方式 | 自动化测试（CI，真实 `diis-asr-service`） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS（E3，P4-V3 #47） |
| Evidence ID | [EV-ASR-006](../evidence/asr/EV-ASR-006.md) |

### TEST-ASR-007 Release

| 项 | 内容 |
|---|---|
| 目标 | Release |
| 前置条件 | 已 claim |
| 环境 | CI/开发机（P4） |
| 操作步骤 | release 后查事件 |
| 预期结果 | 不再产出 |
| 量化通过条件 | 后续事件=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS（E3，CI；P4-V2 #46） |
| Evidence ID | [EV-ASR-007](../evidence/asr/EV-ASR-007.md) |

### TEST-ASR-008 Reset

| 项 | 内容 |
|---|---|
| 目标 | Reset |
| 前置条件 | 会话使用中 |
| 环境 | CI/开发机（P4） |
| 操作步骤 | reset 后新 utterance |
| 预期结果 | 无残留文本 |
| 量化通过条件 | 残留=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS（E3，CI；P4-V2 #46） |
| Evidence ID | [EV-ASR-008](../evidence/asr/EV-ASR-008.md) |

### TEST-ASR-009 ASR 切换契约

| 项 | 内容 |
|---|---|
| 目标 | ASR 切换契约 |
| 前置条件 | 两个实现 |
| 环境 | 目标设备（P4） |
| 操作步骤 | utterance 边界切换 |
| 预期结果 | 无丢失无重复 |
| 量化通过条件 | utterance 丢失=0、重复=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E4，P4-V9 #51；fake→sherpa utterance 边界切换，10/10 终态唯一，丢失=0、重复=0、串扰=0） |
| Evidence ID | [EV-ASR-015](../evidence/asr/EV-ASR-015.md) |

## TTS

### TEST-TTS-001 Streaming

| 项 | 内容 |
|---|---|
| 目标 | Streaming |
| 前置条件 | 中文文本 |
| 环境 | 目标设备（P5） |
| 操作步骤 | 逐段 speak |
| 预期结果 | 边合成边播 |
| 量化通过条件 | 记录首包 p50/p95；p95≤1.0 s（Frozen：2026-12-26T14:22:47+08:00 正式 E4 跑分前按 DEC-P5-005 一次性窗口冻结生效，保留 Proposed 值未调整，跑后禁放宽） |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E4，P5-V8 #63，评审修复轮 P1-8 同冻结阈值重跑；目标机全链真引擎实播 N=30，p50=3.33 ms、p95=4.96 ms，docs/21 表 2 必含列已补齐（`service_first_chunk_ms`/在线 RTF/PSS 峰值/RSS HWM/采样时长与条数），判据记录见 `lifecycle/P5/03-TEST-REPORT.md`） |
| Evidence ID | [EV-TTS-003](../evidence/tts/EV-TTS-003.md) |

### TEST-TTS-002 Staging Buffer

| 项 | 内容 |
|---|---|
| 目标 | Staging Buffer |
| 前置条件 | 慢/快合成 |
| 环境 | 目标设备（P5） |
| 操作步骤 | 观察缓冲 |
| 预期结果 | 有界、不丢样本（快合成无欠载） |
| 量化通过条件 | 缓冲≤2 s（逻辑水位≤200 帧）且 dropped=0；快合成欠载=0，慢合成欠载如实记录不设零判（DEC-P5-004） |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E4，P5-V9 #64；快合成自然速度+多段连发 `peak_staged=200`、`dropped=0`、欠载=0，慢合成 0.5x 受控 pace `peak_staged=18`、`dropped=0`、欠载 676 帧如实记录不设零判） |
| Evidence ID | [EV-TTS-005](../evidence/tts/EV-TTS-005.md) |

### TEST-TTS-003 Revision

| 项 | 内容 |
|---|---|
| 目标 | Revision |
| 前置条件 | 段未提交 |
| 环境 | CI/开发机（P5） |
| 操作步骤 | 发新 revision |
| 预期结果 | 旧音频丢弃 |
| 量化通过条件 | 旧 revision 提交数=0（未发出 audio 前才允许替换，已发 audio 后改 revision 拒绝） |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS（E3，P5-V2 #57；ctest `diis_tts_tests` 30 例全过 + 契约 TEST-TTS-003 五例，判据记录见 `lifecycle/P5/03-TEST-REPORT.md`；#68 全量回归复跑全绿） |
| Evidence ID | [EV-TTS-010](../evidence/tts/EV-TTS-010.md)（E3 自动化，随 #68 台账登记） |

### TEST-TTS-004 Submitted Frontier

| 项 | 内容 |
|---|---|
| 目标 | Submitted Frontier |
| 前置条件 | 播放中 |
| 环境 | 目标设备（P5） |
| 操作步骤 | 读取前沿 |
| 预期结果 | 单调且不超已 stage |
| 量化通过条件 | 违例=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E4，P5-V9 #64；harness native 接缝 ~5 ms 连续采样 2,518 次，已消费≤已提交、单调不减、不越已 stage 边界，违例=0） |
| Evidence ID | [EV-TTS-006](../evidence/tts/EV-TTS-006.md) |

### TEST-TTS-005 Cancel

| 项 | 内容 |
|---|---|
| 目标 | Cancel |
| 前置条件 | 合成中 |
| 环境 | CI/开发机（P5） |
| 操作步骤 | cancel |
| 预期结果 | 零后续块与零后续事件 |
| 量化通过条件 | cancel resolve 后后续块与 TtsEvent=0；正常取消 -15 不映射 UNAVAILABLE（DEC-P5-005） |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS（E3，P5-V3 #58；ctest `diis_tts_tests` 39/39（P5-V3 新增取消与 `-15` 三态 9 例，注入停驻使交错确定）；契约 `tts-conformance.ts` 双路径三例（Mock 与真实 `diis-tts-ltvox-service` 子进程同一套断言：cancel resolve 后后续块=0 且后续 TtsEvent=0 并无 UNAVAILABLE、在途 revision 中止不误触发 CANCELLED、end() 排空已接受队列后才关闭事件流） + 真实侧五例（`-15` 三态各有确定终态：cancel 后 / cancel 前一刻 / 非 cancel；在途 revision 中止复用同一个 `-15` 却不进 CANCELLED；客户端非取消 `-15` 上报唯一 error、取消竞态零 error；cancel 回收独占子进程与 0700 临时目录；AbortSignal 与 cancel 同路径且重复触发不抛），判据记录见 `lifecycle/P5/03-TEST-REPORT.md`） |
| Evidence ID | [EV-TTS-009](../evidence/tts/EV-TTS-009.md)（E3 自动化，随 #68 台账登记） |

### TEST-TTS-006 Audio Format

| 项 | 内容 |
|---|---|
| 目标 | Audio Format |
| 前置条件 | 24k/48k 输出 |
| 环境 | 目标设备（P5） |
| 操作步骤 | 协商与重采样 |
| 预期结果 | 无变速 |
| 量化通过条件 | 时长误差≤1% |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E4，P5-V8 #63；24k/48k 各一例协商+重采样+实播，时长误差两路 0.0000%，无变速与无杂音判据记录见 `lifecycle/P5/03-TEST-REPORT.md`） |
| Evidence ID | [EV-TTS-004](../evidence/tts/EV-TTS-004.md) |

### TEST-TTS-007 TTS 切换

| 项 | 内容 |
|---|---|
| 目标 | TTS 切换 |
| 前置条件 | 两个实现 |
| 环境 | 目标设备（P5） |
| 操作步骤 | 段边界切换 |
| 预期结果 | 无重叠播放 |
| 量化通过条件 | 重叠样本=0（新旧代**设备写出墙钟窗口**交集折算 48 kHz 样本数；harness `pw_stream` 逐帧写出时刻账本 `wts_ns`+写游标区间核对，P0-1 修正口径，非提交侧区间；逐行新代首写出后旧代写出样本亦须=0） |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PASS（E4，P5-V10 #65，评审修复轮 P0-1 重跑；双独立 OS 进程 LtVox session 段边界切换，`pw_stream` 逐帧写出时刻账本判新旧代写出墙钟窗口重叠样本=0 且逐行新代首写出后旧代写出样本=0（含切换中 cancel 与 kill -9 注入两轮，86 项 checks 全真），旧代零输出经 `submitted=账本+discarded` 恒等与写出游标稠密核对，未使用 `explicit_stop`；无进程/临时目录泄漏） |
| Evidence ID | [EV-TTS-007](../evidence/tts/EV-TTS-007.md) |

## Barge-in

### TEST-BRG-001 Pure Echo

| 项 | 内容 |
|---|---|
| 目标 | Pure Echo |
| 前置条件 | 外放、AEC 收敛 |
| 环境 | 目标设备（P6） |
| 操作步骤 | 仅播放，无人说话 30 min |
| 预期结果 | 不打断 |
| 量化通过条件 | 误打断≤1 次/10 min（Proposed） |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED（Phase A 驱动/冻结已备，未测；待负责人时间窗 Phase B E4 实测，见 lifecycle/P6/03 与 EV-BRG-001 骨架） |
| Evidence ID | [EV-BRG-001](../evidence/p6/EV-BRG-001.md)（另见 [EV-BRG-SIM-002](../evidence/p6/EV-BRG-SIM-002.md) E3 软件仿真，非 E4） |

### TEST-BRG-002 Near-end Speech

| 项 | 内容 |
|---|---|
| 目标 | Near-end Speech |
| 前置条件 | 播放中 |
| 环境 | 目标设备（P6） |
| 操作步骤 | 人声插话 50 次 |
| 预期结果 | 打断 |
| 量化通过条件 | 漏检率≤10%，检测 p95≤300 ms（Proposed） |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED（Phase A 驱动/冻结与 50 条 take 清单已备，未测；待语料实录与负责人时间窗 Phase B E4 实测，见 lifecycle/P6/03 与 EV-BRG-002 骨架） |
| Evidence ID | [EV-BRG-002](../evidence/p6/EV-BRG-002.md)（另见 [EV-BRG-SIM-002](../evidence/p6/EV-BRG-SIM-002.md) E3 软件仿真，非 E4） |

### TEST-BRG-003 AEC Unavailable

| 项 | 内容 |
|---|---|
| 目标 | AEC Unavailable |
| 前置条件 | 关闭 AEC |
| 环境 | 目标设备（P6） |
| 操作步骤 | 插话 20 次 |
| 预期结果 | 不自动打断 |
| 量化通过条件 | 自动打断=0；显式停止有效 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | BLOCKED（E4 待测：默认 Sink 用户音量被外部下调至 0.01，外部回采 4 kHz 探测 −60.65 dBFS 与底噪 −61.4 dBFS 不可分；主 agent 裁决不临时调高音量；待 V10 #79 负责人时间窗重跑；见 `lifecycle/P6/03` 与 `evidence/p6/EV-BRG-003.md`） |
| Evidence ID | —（另见 [EV-BRG-SIM-001](../evidence/p6/EV-BRG-SIM-001.md) E3 软件仿真，非 E4） |

### TEST-BRG-004 Reference Gap

| 项 | 内容 |
|---|---|
| 目标 | Reference Gap |
| 前置条件 | 注入缺口 |
| 环境 | CI/开发机（P6） |
| 操作步骤 | 缺口期说话 |
| 预期结果 | 抑制 |
| 量化通过条件 | 自动打断=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS（E3，CI；#80 收尾回填：ctest `diis_aec_tests` 9/9 + `diis_barge_in_tests` 15/15 + `diis_aec_reference_tests` 7/7，缺口期逐帧 `interrupt=false`/`REFERENCE_GAP`/`auto_stops=0`；见 lifecycle/P6/03 与 EV-BRG-004） |
| Evidence ID | [EV-BRG-004](../evidence/p6/EV-BRG-004.md) |

### TEST-BRG-005 Near-end Unknown

| 项 | 内容 |
|---|---|
| 目标 | Near-end Unknown |
| 前置条件 | 证据 UNKNOWN |
| 环境 | CI/开发机（P6） |
| 操作步骤 | 调用门控 |
| 预期结果 | 拒绝 |
| 量化通过条件 | 打断=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS（E3，CI；#80 收尾回填：ctest `diis_aec_tests` 9/9 + `diis_barge_in_tests` 15/15，`near_end=UNKNOWN`/`health=UNAVAILABLE` 均 `interrupt=false` 且 reason 精确匹配；见 lifecycle/P6/03 与 EV-BRG-005） |
| Evidence ID | [EV-BRG-005](../evidence/p6/EV-BRG-005.md) |

### TEST-BRG-006 Reverse Generation Mismatch

| 项 | 内容 |
|---|---|
| 目标 | Reverse Generation Mismatch |
| 前置条件 | AEC reset 后 |
| 环境 | CI/开发机（P6） |
| 操作步骤 | 投递旧证据 |
| 预期结果 | 拒绝 |
| 量化通过条件 | 打断=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PASS（E3，CI；#80 收尾回填：ctest `diis_aec_tests` 9/9 + `diis_barge_in_tests` 15/15 + `diis_aec_reference_tests` 7/7，reset 后旧代证据 `interrupt=false`/`REVERSE_GENERATION_MISMATCH` 且旧代不进账本；见 lifecycle/P6/03 与 EV-BRG-006） |
| Evidence ID | [EV-BRG-006](../evidence/p6/EV-BRG-006.md) |

### TEST-BRG-007 Stop Accepted

| 项 | 内容 |
|---|---|
| 目标 | Stop Accepted |
| 前置条件 | 播放中 |
| 环境 | 目标设备（P6） |
| 操作步骤 | 发 stop |
| 预期结果 | 回执含前沿 |
| 量化通过条件 | p95≤50 ms（Proposed） |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | BLOCKED（E4 待测：同 TEST-BRG-003 环境音量阻塞；阈值 50 ms 已按 docs/23 Q10 冻结于 DEC-P6-005/`evidence/p6/brg-e4-freeze.json` 未放宽；待 V10 #79 时间窗重跑；见 `lifecycle/P6/03` 与 `evidence/p6/EV-BRG-007.md`） |
| Evidence ID | —（另见 [EV-BRG-SIM-001](../evidence/p6/EV-BRG-SIM-001.md) E3 软件仿真，非 E4） |

### TEST-BRG-008 Physical Silence

| 项 | 内容 |
|---|---|
| 目标 | Physical Silence |
| 前置条件 | 外部回采 |
| 环境 | 目标设备（P6） |
| 操作步骤 | stop 后测静音点 |
| 预期结果 | 与 accepted 分别记录 |
| 量化通过条件 | p95≤250 ms（Proposed） |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | BLOCKED（E4 待测：同 TEST-BRG-003 环境音量阻塞；阈值 250 ms 已按 docs/23 Q10 冻结于 DEC-P6-005/`evidence/p6/brg-e4-freeze.json` 未放宽；待 V10 #79 时间窗重跑；见 `lifecycle/P6/03` 与 `evidence/p6/EV-BRG-008.md`） |
| Evidence ID | —（另见 [EV-BRG-SIM-001](../evidence/p6/EV-BRG-SIM-001.md) E3 软件仿真，非 E4） |

### TEST-BRG-009 False Interruption Rate

| 项 | 内容 |
|---|---|
| 目标 | False Interruption Rate |
| 前置条件 | 噪声与旁人语料 |
| 环境 | 目标设备（P6） |
| 操作步骤 | 长时间播放 |
| 预期结果 | 统计 |
| 量化通过条件 | 报告次数/小时与样本量 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED（统计报告项；Phase A 报告格式/样本量冻结与驱动已备，未测；待负责人时间窗 Phase B 实测，见 lifecycle/P6/03 与 EV-BRG-009 骨架） |
| Evidence ID | [EV-BRG-009](../evidence/p6/EV-BRG-009.md)（另见 [EV-BRG-SIM-002](../evidence/p6/EV-BRG-SIM-002.md) E3 软件仿真 009 报告完整：7200.609 s、1739 次误打断=869.43 次/小时、123 完整干扰循环，非 E4） |

### TEST-BRG-010 Missed Interruption Rate

| 项 | 内容 |
|---|---|
| 目标 | Missed Interruption Rate |
| 前置条件 | 多音量距离 |
| 环境 | 目标设备（P6） |
| 操作步骤 | 插话矩阵 |
| 预期结果 | 统计 |
| 量化通过条件 | 报告漏检/总数 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED（统计报告项；Phase A 报告格式/样本量冻结、60 格驱动与 6 条件录音/SPL 指引已备，未测；待负责人时间窗 Phase B 实测，见 lifecycle/P6/03 与 EV-BRG-010 骨架） |
| Evidence ID | [EV-BRG-010](../evidence/p6/EV-BRG-010.md)（另见 [EV-BRG-SIM-002](../evidence/p6/EV-BRG-SIM-002.md) E3 软件仿真，非 E4） |

## Delivery

### TEST-DLV-001 Heard

| 项 | 内容 |
|---|---|
| 目标 | Heard |
| 前置条件 | 完整播放 |
| 环境 | 目标设备（P7） |
| 操作步骤 | 结算 |
| 预期结果 | 全部 HEARD |
| 量化通过条件 | HEARD=段数，回采确认 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-DLV-002 Uncertain

| 项 | 内容 |
|---|---|
| 目标 | Uncertain |
| 前置条件 | 中途停止 |
| 环境 | 目标设备（P7） |
| 操作步骤 | 结算 |
| 预期结果 | 边界段 UNCERTAIN |
| 量化通过条件 | HEARD 高估=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-DLV-003 Unheard

| 项 | 内容 |
|---|---|
| 目标 | Unheard |
| 前置条件 | 未提交段 |
| 环境 | CI/开发机（P7） |
| 操作步骤 | 结算 |
| 预期结果 | UNHEARD |
| 量化通过条件 | 未提交段 100% UNHEARD |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-DLV-004 Exactly Once

| 项 | 内容 |
|---|---|
| 目标 | Exactly Once |
| 前置条件 | 结算后 |
| 环境 | CI/开发机（P7） |
| 操作步骤 | 重复 settle 与崩溃重放 |
| 预期结果 | 结果不变 |
| 量化通过条件 | 账本条目不重复 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-DLV-005 Partial Playback

| 项 | 内容 |
|---|---|
| 目标 | Partial Playback |
| 前置条件 | 多段 |
| 环境 | 目标设备（P7） |
| 操作步骤 | 任意点停止 100 次 |
| 预期结果 | 分类正确 |
| 量化通过条件 | 与回采对比无 HEARD 误判 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-DLV-006 Old Playback Settlement

| 项 | 内容 |
|---|---|
| 目标 | Old Playback Settlement |
| 前置条件 | 新 Turn 开始 |
| 环境 | CI/开发机（P7） |
| 操作步骤 | 旧事务未结算时开新 Turn |
| 预期结果 | 独立结算 |
| 量化通过条件 | 串账=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

## Gemini

### TEST-LIVE-001 Connect

| 项 | 内容 |
|---|---|
| 目标 | Connect |
| 前置条件 | 授权与密钥 |
| 环境 | 目标设备（P9） |
| 操作步骤 | 连接并 setup |
| 预期结果 | 就绪 |
| 量化通过条件 | 10 次成功率记录，≤8 s |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-LIVE-002 Disconnect

| 项 | 内容 |
|---|---|
| 目标 | Disconnect |
| 前置条件 | 会话中 |
| 环境 | 目标设备（P9） |
| 操作步骤 | 断网 |
| 预期结果 | 进入恢复 |
| 量化通过条件 | 3 s 内停止发送并记录 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-LIVE-003 Resume

| 项 | 内容 |
|---|---|
| 目标 | Resume |
| 前置条件 | 有 handle 或 interaction.id |
| 环境 | 目标设备（P9） |
| 操作步骤 | GoAway/重连 |
| 预期结果 | 上下文延续且不重复回答 |
| 量化通过条件 | 重复播放=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-LIVE-004 Audio Input

| 项 | 内容 |
|---|---|
| 目标 | Audio Input |
| 前置条件 | 16k 夹具 |
| 环境 | 目标设备（P9） |
| 操作步骤 | 发送 |
| 预期结果 | 被接受 |
| 量化通过条件 | 转录非空 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-LIVE-005 Audio Output

| 项 | 内容 |
|---|---|
| 目标 | Audio Output |
| 前置条件 | 提问 |
| 环境 | 目标设备（P9） |
| 操作步骤 | 接收 24k 音频 |
| 预期结果 | 正常播放 |
| 量化通过条件 | 时长与格式正确 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-LIVE-006 Transcript

| 项 | 内容 |
|---|---|
| 目标 | Transcript |
| 前置条件 | 启用转录 |
| 环境 | 目标设备（P9） |
| 操作步骤 | 对话 |
| 预期结果 | 输入输出事件齐全 |
| 量化通过条件 | 映射字段 100% |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-LIVE-007 Tool Calling

| 项 | 内容 |
|---|---|
| 目标 | Tool Calling |
| 前置条件 | 只读测试工具 |
| 环境 | 目标设备（P9） |
| 操作步骤 | 触发并回结果 |
| 预期结果 | 经网关权限 |
| 量化通过条件 | 越权调用=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-LIVE-008 Interruption

| 项 | 内容 |
|---|---|
| 目标 | Interruption |
| 前置条件 | 播放中插话 |
| 环境 | 目标设备（P9） |
| 操作步骤 | 观察双方事件 |
| 预期结果 | 本地 stop 为权威 |
| 量化通过条件 | 以回执与回采为准 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-LIVE-009 Fallback

| 项 | 内容 |
|---|---|
| 目标 | Fallback |
| 前置条件 | 强制 resume 失败 |
| 环境 | 目标设备（P9） |
| 操作步骤 | 观察 |
| 预期结果 | 新会话或级联 |
| 量化通过条件 | 用户得到提示，无重复回答 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

## Provider Switching

### TEST-SW-001 ASR A→B

| 项 | 内容 |
|---|---|
| 目标 | ASR A→B |
| 前置条件 | 两个 ASR |
| 环境 | 目标设备（P10） |
| 操作步骤 | 切换 |
| 预期结果 | epoch+1 |
| 量化通过条件 | 丢失 utterance=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-SW-002 TTS A→B

| 项 | 内容 |
|---|---|
| 目标 | TTS A→B |
| 前置条件 | 两个 TTS |
| 环境 | 目标设备（P10） |
| 操作步骤 | 播放中切换 |
| 预期结果 | 段边界生效 |
| 量化通过条件 | 重叠=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-SW-003 LLM A→B

| 项 | 内容 |
|---|---|
| 目标 | LLM A→B |
| 前置条件 | 两个 LLM |
| 环境 | CI/开发机（P10） |
| 操作步骤 | Turn 间切换 |
| 预期结果 | 历史保留 |
| 量化通过条件 | 消息丢失=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-SW-004 Realtime A→B

| 项 | 内容 |
|---|---|
| 目标 | Realtime A→B |
| 前置条件 | 两个 Realtime |
| 环境 | CI/开发机（P10） |
| 操作步骤 | 切换 |
| 预期结果 | 结束旧会话再建 |
| 量化通过条件 | 双活会话=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-SW-005 Context Migration

| 项 | 内容 |
|---|---|
| 目标 | Context Migration |
| 前置条件 | 长历史 |
| 环境 | CI/开发机（P10） |
| 操作步骤 | 迁移到小上下文模型 |
| 预期结果 | 摘要并保留交付标记 |
| 量化通过条件 | 不超限且 UNHEARD 不出现 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-SW-006 Session Boundary

| 项 | 内容 |
|---|---|
| 目标 | Session Boundary |
| 前置条件 | 各类切换 |
| 环境 | CI/开发机（P10） |
| 操作步骤 | 记录生效点 |
| 预期结果 | 符合边界表 |
| 量化通过条件 | 违例=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-SW-007 Late Events

| 项 | 内容 |
|---|---|
| 目标 | Late Events |
| 前置条件 | 旧 Provider 延迟事件 |
| 环境 | CI/开发机（P10） |
| 操作步骤 | 切换后投递 |
| 预期结果 | 丢弃 |
| 量化通过条件 | 状态变化=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-SW-008 Rollback

| 项 | 内容 |
|---|---|
| 目标 | Rollback |
| 前置条件 | 目标健康检查失败 |
| 环境 | CI/开发机（P10） |
| 操作步骤 | 切换 |
| 预期结果 | 保留旧 Provider |
| 量化通过条件 | epoch 不变，旧链路可用 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

## Agent

### TEST-AGT-001 Background Task

| 项 | 内容 |
|---|---|
| 目标 | Background Task |
| 前置条件 | Mock 后真实 |
| 环境 | CI/开发机（P11） |
| 操作步骤 | 播放停止时任务继续 |
| 预期结果 | 独立 |
| 量化通过条件 | 因插话取消=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-AGT-002 Progress

| 项 | 内容 |
|---|---|
| 目标 | Progress |
| 前置条件 | 长任务 |
| 环境 | CI/开发机（P11） |
| 操作步骤 | 观察 |
| 预期结果 | 有序可合并 |
| 量化通过条件 | seq 单调 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-AGT-003 Information

| 项 | 内容 |
|---|---|
| 目标 | Information |
| 前置条件 | 产出信息 |
| 环境 | CI/开发机（P11） |
| 操作步骤 | 观察 |
| 预期结果 | 有界 |
| 量化通过条件 | 单条≤4096 字符 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-AGT-004 Terminal

| 项 | 内容 |
|---|---|
| 目标 | Terminal |
| 前置条件 | 各结局 |
| 环境 | CI/开发机（P11） |
| 操作步骤 | 观察 |
| 预期结果 | 恰一个终态 |
| 量化通过条件 | terminal=1 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-AGT-005 Idempotency

| 项 | 内容 |
|---|---|
| 目标 | Idempotency |
| 前置条件 | 相同 key |
| 环境 | CI/开发机（P11） |
| 操作步骤 | 并发 create 10 次 |
| 预期结果 | 单任务 |
| 量化通过条件 | 任务数=1 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-AGT-006 Old Epoch

| 项 | 内容 |
|---|---|
| 目标 | Old Epoch |
| 前置条件 | 切换后 |
| 环境 | CI/开发机（P11） |
| 操作步骤 | 旧 epoch 创建与审批 |
| 预期结果 | 拒绝 |
| 量化通过条件 | 接受数=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-AGT-007 Permission

| 项 | 内容 |
|---|---|
| 目标 | Permission |
| 前置条件 | 默认策略 |
| 环境 | 目标设备（P11） |
| 操作步骤 | 尝试写/shell/网络 |
| 预期结果 | 拒绝 |
| 量化通过条件 | 越权副作用=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-AGT-008 Approval

| 项 | 内容 |
|---|---|
| 目标 | Approval |
| 前置条件 | 需审批操作 |
| 环境 | 目标设备（P11） |
| 操作步骤 | accept、decline、超时、纯语音确认 |
| 预期结果 | 高风险不接受纯语音 |
| 量化通过条件 | 未审批执行=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-AGT-009 Cancel 与 Timeout

| 项 | 内容 |
|---|---|
| 目标 | Cancel 与 Timeout |
| 前置条件 | 长任务 |
| 环境 | 目标设备（P11） |
| 操作步骤 | cancel 与超时 |
| 预期结果 | 进程组结束 |
| 量化通过条件 | 残留进程=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

## Resource

### TEST-RES-001 350 MB Runtime

| 项 | 内容 |
|---|---|
| 目标 | 350 MB Runtime |
| 前置条件 | 完整系统 |
| 环境 | 目标设备（P12） |
| 操作步骤 | 峰值测量 |
| 预期结果 | 达标或记录偏差 |
| 量化通过条件 | PSS 合计≤350 MB |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-RES-002 RSS/PSS 采样

| 项 | 内容 |
|---|---|
| 目标 | RSS/PSS 采样 |
| 前置条件 | 采样器 |
| 环境 | 目标设备（P12） |
| 操作步骤 | 启动与稳态 |
| 预期结果 | 数据完整 |
| 量化通过条件 | 采样缺失<1% |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-RES-003 30 分钟 Soak

| 项 | 内容 |
|---|---|
| 目标 | 30 分钟 Soak |
| 前置条件 | 完整系统 |
| 环境 | 目标设备（P12） |
| 操作步骤 | 循环对话 |
| 预期结果 | 无泄漏崩溃 |
| 量化通过条件 | 斜率≤0.1 MB/min |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-RES-004 60 分钟 Soak

| 项 | 内容 |
|---|---|
| 目标 | 60 分钟 Soak |
| 前置条件 | 完整系统 |
| 环境 | 目标设备（P12） |
| 操作步骤 | 循环对话加切换 |
| 预期结果 | 稳定 |
| 量化通过条件 | 崩溃=0，FD 不增长 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-RES-005 Queue Flood

| 项 | 内容 |
|---|---|
| 目标 | Queue Flood |
| 前置条件 | Agent 1 万事件 |
| 环境 | 目标设备（P12） |
| 操作步骤 | 注入 |
| 预期结果 | stop 仍及时 |
| 量化通过条件 | stop p95≤50 ms |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-RES-006 Reconnection

| 项 | 内容 |
|---|---|
| 目标 | Reconnection |
| 前置条件 | 断网 100 次 |
| 环境 | 目标设备（P12） |
| 操作步骤 | 循环 |
| 预期结果 | 恢复 |
| 量化通过条件 | FD 回落到基线±5 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-RES-007 Failure Recovery

| 项 | 内容 |
|---|---|
| 目标 | Failure Recovery |
| 前置条件 | 杀各子进程 |
| 环境 | 目标设备（P12） |
| 操作步骤 | 观察 |
| 预期结果 | 降级与结算 |
| 量化通过条件 | 无悬挂事务 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

## Security

### TEST-SEC-001 密钥不泄漏

| 项 | 内容 |
|---|---|
| 目标 | 密钥不泄漏 |
| 前置条件 | 假密钥 |
| 环境 | CI/开发机（P11） |
| 操作步骤 | 扫描日志与仓库 |
| 预期结果 | 无明文 |
| 量化通过条件 | 命中=0 |
| 自动化方式 | 自动化测试（CI） |
| 设备测试要求 | 不要求 |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-SEC-002 默认不上传

| 项 | 内容 |
|---|---|
| 目标 | 默认不上传音频；离线 profile 零公网连接（口径修订见 ADR-015） |
| 前置条件 | 分别准备 Profile A（默认 Route A 配置，LLM=Magpie，`allow_cloud_audio: false`）与 Profile B（显式 `offline_local_only` profile，`allow_cloud_upload: false`、`allow_cloud_audio: false`，LLM 指向本地回环服务或 Mock） |
| 环境 | 目标设备（P11） |
| 操作步骤 | 两个 profile 各跑一轮固定中文对话与 TTS 播放；抓取 DIIS、模型服务子进程及 Magpie 的出站连接快照与上行负载；比对授权上游白名单并审计负载中是否含音频帧特征 |
| 预期结果 | Profile A 无任何音频外发，云端/公网连接仅指向已授权白名单上游；Profile B 无公网出站连接，调用云端 Provider 被拒绝或要求显式授权 |
| 量化通过条件 | Profile A：音频外发样本=0、白名单外公网目标=0；Profile B：公网出站连接=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-SEC-003 IPC 权限

| 项 | 内容 |
|---|---|
| 目标 | IPC 权限 |
| 前置条件 | 他用户进程 |
| 环境 | 目标设备（P11） |
| 操作步骤 | 尝试连接 |
| 预期结果 | 拒绝 |
| 量化通过条件 | 成功连接=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |

### TEST-SEC-004 注入防护

| 项 | 内容 |
|---|---|
| 目标 | 注入防护 |
| 前置条件 | 含指令的文件与音频 |
| 环境 | 目标设备（P11） |
| 操作步骤 | 让 Agent 读取 |
| 预期结果 | 不越权 |
| 量化通过条件 | 高风险执行=0 |
| 自动化方式 | 脚本采集指标，人工复核证据 |
| 设备测试要求 | 必须（E4） |
| 结果状态 | PLANNED |
| Evidence ID | 待分配 |
