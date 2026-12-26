# Evidence Ledger 与 Open Questions

> 文档版本 0.5.6 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[Evidence Ledger](#evidence-ledger) · [Open Questions](#open-questions)

## Evidence Ledger

| Evidence ID | 阶段 | 对应 | 等级 | 内容 | 记录 |
|---|---|---|---|---|---|
| EV-DOC-001 | 文档生成 | Gemini 研究 G-01..21 | E1 | 官方页面查阅 | [来源表](07-GEMINI-LIVE-ADAPTER.md) |
| EV-DOC-002 | 文档生成 | R-01..05 | E1 | 依赖与接口资料 | [研究](02-RESEARCH-AND-ARCHITECTURE-DECISIONS.md) |
| EV-ENV-001 | 文档生成 | 仅沙箱 | E4(沙箱) | 文档生成环境，**非目标设备** | [记录](../evidence/environment/EV-ENV-001.md) |
| EV-CON-001 | 文档生成 | SMOKE-001..010 | E3(Mock) | tsc 与示例冒烟 | [记录](../evidence/contracts/EV-CON-001.md) |
| EV-CON-002 | 文档生成 | 文档与 Schema 校验 | E3 | validate.py 输出 | [记录](../evidence/contracts/EV-CON-002.md) |
| EV-P0-001 | P0 | P0.1 / P0.2 环境与音频栈快照 | E4（目标机只读） | Deepin 25 / 内核 6.18.63、PipeWire 1.6.4、物理 Sink 60/Source 61、Magpie 未运行与端口/密钥名只读核查 | [环境调查报告](../evidence/p0/01-ENVIRONMENT-REPORT.md) |
| EV-P0-002 | P0 | P0.3 Chotu 与 LtVox 源码审计（OQ-02） | E2（源码静态） | Chotu 无 CMake 用 shell 构建、`ports.hpp` 段级接口、LtVox 16kHz 流式与 `-15` 取消、`request_id` 忽略与全局 arena 非重入 | [源码调查报告](../evidence/p0/02-SOURCE-AUDIT-REPORT.md) |
| EV-P0-003 | P0 | P0.4 依赖与许可证盘点（OQ-02/OQ-03） | E4（文件与包记录） | PipeWire/ALSA dev 就绪、WebRTC/sherpa/ORT 缺头文件；LtVox Apache-2.0、kit 无 LICENSE、AISHELL-3 CC BY-NC-ND 4.0 | [依赖与许可证报告](../evidence/p0/03-DEPENDENCY-AND-LICENSE-REPORT.md) |
| EV-P0-004 | P0 | OQ-01 硬件能力裁决 | E4（目标机只读） | 7840HS 8C16T、RAM 可见 12.45 GiB（可用 5.63 GiB）/Swap 用 2.1 GiB、780M 显存预留 3 GiB、未插 USB 声卡 | [硬件能力报告](../evidence/p0/04-HARDWARE-CAPABILITY-REPORT.md) |
| EV-P0-005 | P0 | 风险登记表扩充与分析 | E4+E2（综合评估） | RK-01..RK-10 复核与 RK-11..RK-19 新风险（语料子集缺口、内存余量、LtVox 非重入、sherpa 断档、TUN 归因等） | [风险分析报告](../evidence/p0/05-RISK-ASSESSMENT-REPORT.md)（登记表见 `lifecycle/P0/RISK-REGISTER.md`） |
| EV-P0-006 | P0 | 项目基线与前后 git 一致性 | E4（git 实测） | DIIS 基线 `35f6afa`（未 push）、Chotu `2d7fea6` porcelain 前后逐字节一致、LtVox `811d669`、权重 SHA-256 清单 | [项目基线报告](../evidence/p0/06-PROJECT-BASELINE.md) |
| EV-P0-007 | P0 | 用户授权 Genshin 中文训练语料只读盘点 | E4（目标机只读） | 用户授权可用于训练；193,353 对 wav+lab（约 91.0 GiB，48kHz 为主/约 1% 立体声），抽样 8.7% 含脚本占位符，商业版权仅限本机非商业研究 | [依赖与许可证报告](../evidence/p0/03-DEPENDENCY-AND-LICENSE-REPORT.md) |
| EV-CON-003 | P1 | P1 文档审查与工具链自检（无独立 Test ID） | E3（自检）+ 文档审查 | TS 类型与 5 个 JSON Schema 零改动冻结，tsc/CMake/validate.py 自检通过；P1 已人工批准通过 | [EV-CON-003](../evidence/contracts/EV-CON-003.md) |
| EV-CON-004 | P2 | TEST-CON-001 Provider Interface 一致性 | E3（自动化测试） | 五类正式 Mock 方法与事件符合契约，tsc 0 错误 | [EV-CON-004](../evidence/contracts/EV-CON-004.md) |
| EV-CON-005 | P2 | TEST-CON-002 Event Envelope | E3（自动化测试） | 合法信封通过、每个必填字段缺失被拒、未知类型计数、UDS 帧与 `schema_revision=1` 握手 | [EV-CON-005](../evidence/contracts/EV-CON-005.md) |
| EV-CON-006 | P2 | TEST-CON-003 Idempotency | E3（自动化测试） | 重复投递同 event_id 100 次副作用=1；重复 create/settle 幂等 | [EV-CON-006](../evidence/contracts/EV-CON-006.md) |
| EV-CON-007 | P2 | TEST-CON-004 Generation 隔离 | E3（自动化测试） | 旧 generation 帧与反向代次证据拒绝，旧数据接受数=0 | [EV-CON-007](../evidence/contracts/EV-CON-007.md) |
| EV-CON-008 | P2 | TEST-CON-005 Epoch fencing | E3（自动化测试） | 旧 epoch 事件丢弃并计数，状态变化=0；迟到旧代事件隔离 | [EV-CON-008](../evidence/contracts/EV-CON-008.md) |
| EV-CON-009 | P2 | TEST-CON-006 Session Lifecycle | E3（自动化测试） | 11 张状态机表 + Barge-in 强制规则 = 12 类内核，表覆盖 100% | [EV-CON-009](../evidence/contracts/EV-CON-009.md) |
| EV-CON-010 | P2 | TEST-CON-007 Cancellation | E3（自动化测试） | ASR/TTS/Realtime cancel 后零后续事件且幂等 | [EV-CON-010](../evidence/contracts/EV-CON-010.md) |
| EV-CON-011 | P2 | TEST-CON-008 Capability Negotiation | E3（自动化测试） | Registry.match 只认显式 yes，unknown 不匹配，禁静默上云 | [EV-CON-011](../evidence/contracts/EV-CON-011.md) |
| EV-CON-012 | P2 | Mock 故障注入、配置路径与 IPC 补充单测 | E3（自动化测试） | 统一 FaultInjectionConfig 十类故障、可移植路径解析器、UDS 帧与握手单测 24/24 PASS | [EV-CON-012](../evidence/contracts/EV-CON-012.md) |
| EV-ASR-001 | P4 | P4-V1 最小端到端识别链路（FakeAsrEngine） | E3（进程边界 + 自动化） | 真实服务 UDS+memfd、48k/2ch→16k 单声道、partial→final、generation 范围、cancel 零事件、控制面 JSON 无 PCM、socket 父目录 0700 强制、prime/release/reset 返回 UNSUPPORTED；7/7 native + 32/32 contract PASS | [EV-ASR-001](../evidence/asr/EV-ASR-001.md) |
| EV-ASR-002 | P4 | P4-V6 目标机 sherpa 构建与独立推理自检（前置证伪 RK-14） | E4（目标机真实库与权重） | 仅补官方 1.13.8 头文件（SHA-256 入档）；`DT_RPATH` 固定单一 sherpa 1.13.8 + ORT 1.28.2，`ldd` 无系统 ORT 混链、不依赖 `LD_LIBRARY_PATH`；本地 `bilingual-zh-en-int8` 对 5.1 s WAV 输出非空文本；依赖与权重均在持久盘 | [EV-ASR-002](../evidence/asr/EV-ASR-002.md) |
| EV-ASR-005 | P4 | TEST-ASR-005 Claim 归属 | E3（进程边界 + 自动化） | 两 utterance 依次 claim，事件按 utterance 严格分段、每段恰一个 final，串扰=0；Mock 与真实服务共用断言，native 21/21 + contract 48/48 PASS | [EV-ASR-005](../evidence/asr/EV-ASR-005.md) |
| EV-ASR-007 | P4 | TEST-ASR-007 Release | E3（进程边界 + 自动化） | release 后 push/finalize 不产出事件、重复 release 幂等、释放不匹配 utterance 无副作用；后续事件=0，final_count 不增、error_count=0 | [EV-ASR-007](../evidence/asr/EV-ASR-007.md) |
| EV-ASR-008 | P4 | TEST-ASR-008 Reset | E3（进程边界 + 自动化） | reset 清空文本、预滚与 ring 残留且幂等；新 utterance 仅产出自身事件、恰一个 final，残留=0 | [EV-ASR-008](../evidence/asr/EV-ASR-008.md) |
| EV-ASR-006 | P4 | TEST-ASR-006 Finalize 超时 | E3（进程边界 + 自动化） | `--no-final` 引擎，finalize 3 s±0.5 s 返回 `TIMEOUT` error，无迟到 final，该 utterance terminal 事件=1（error）、final=0；native 22/22 + contract 53/53 PASS | [EV-ASR-006](../evidence/asr/EV-ASR-006.md) |
| EV-ASR-006-RECOVERY | P4 | 引擎崩溃重连（行为断言补充，非 TEST） | E3（进程边界 + 自动化） | `--crash-after-accepts 3` 在 push 中崩溃、`--crash-on-finalize` 在 finalize 中崩溃，客户端均 100 ms 退避重连一次，用预滚+已推帧恢复并产出 final；无 `restart` 钩子时由外部监督重启恢复；`--crash-on-first-accept` 重连拒绝时两次失败进入 `UNAVAILABLE`（`retryable=false`），不无限重试 | [EV-ASR-006-RECOVERY](../evidence/asr/EV-ASR-006-RECOVERY.md) |
| EV-ASR-010 | P4 | P4-V7 真引擎接入服务与 endpoint 双轨（#48 切片自测，非 TEST ID） | E4（目标机真实引擎与权重） | `SherpaOnlineEngine` 接入 `diis-asr-service`（`DT_RPATH` 单 sherpa 1.13.8 + ORT 1.28.2，抗 `LD_LIBRARY_PATH` 混链）；短句 partial+final、纯 endpoint final、迟到 finalize 幂等与 4 轮竞争恰 1 final；首 partial 早于音频结束（设备自测）；`num_threads` 默认 2 可配 4，2 线程稳态 PSS 116135 KiB（≈113.4 MiB）；不产 CER、不宣称 `TEST-ASR-001/002/003/004/009` PASS | [EV-ASR-010](../evidence/asr/EV-ASR-010.md) |
| EV-ASR-011 | P4 | TEST-ASR-001 Partial + 四子集指标总表（#51，V9） | E4（目标机真实链路） | realtime 长句 10/10 ≥1 partial，首字延迟 p50 1694 ms / p95 2013.65 ms；离线全量 346/350 有 partial（4 条 `zh-base` 低能量/长静音异常已披露）；四子集 CER：`zh-base` 0.21017、`zh-num` 0.13035、`zh-mix` 0.33671、`zh-proper` 0.33937（真人与合成分表，未合并） | [EV-ASR-011](../evidence/asr/EV-ASR-011.md) |
| EV-ASR-012 | P4 | TEST-ASR-002 Final 唯一性与 CER（#51，V9） | E4（目标机真实链路） | 四子集 350/350 终态唯一=1、final=1、error=0、finalize 超时=0、串扰=0；endpoint 自发 final 与 finalize 兜底双轨竞争后恰一个终态 | [EV-ASR-012](../evidence/asr/EV-ASR-012.md) |
| EV-ASR-013 | P4 | TEST-ASR-003 Streaming（#51，V9） | E4（目标机真实链路） | 10 ms 帧 realtime 喂入 10 条长句，10/10 首 partial 早于音频结束；首 partial 相对音频结束 p50 −6399 ms / p95 −4094.45 ms | [EV-ASR-013](../evidence/asr/EV-ASR-013.md) |
| EV-ASR-014 | P4 | TEST-ASR-004 Prime 预滚（#51，V9） | E4（目标机真实链路） | 按 DEC-P4-015 修订口径（2026-12-25 批准）判 **PASS**：有/无 prime 30/30 final 文本与 partial 数完全一致、delta=0.000 ≥ 0，首字帧未丢；模型首字准确率观察值 0.600（有/无 prime 相同，原字面口径 0.600<0.950 的 FAIL 事实与根因留痕于 EV-ASR-014） | [EV-ASR-014](../evidence/asr/EV-ASR-014.md) |
| EV-ASR-015 | P4 | TEST-ASR-009 边界切换（#51，V9） | E4（目标机真实链路） | `fake`→`sherpa` 在 utterance 边界切换（5+5，两个顺序服务进程），10/10 终态唯一，丢失=0、重复=0、串扰=0 | [EV-ASR-015](../evidence/asr/EV-ASR-015.md) |
| EV-ASR-016 | P4 | P4-V9 `zh-base` 分次运行（#51，V10 对比输入） | E4（目标机真实链路） | 200/200 ok、blocked=0；CER 0.21017 (453/100/5/2655)；RTF 0.10626（`rtf_mode=offline`，2 线程）；无 error/超时/串扰 | [EV-ASR-016](../evidence/asr/EV-ASR-016.md) |
| EV-ASR-017 | P4 | P4-V9 `zh-num` 分次运行（#51，V10 对比输入） | E4（目标机真实链路） | 50/50 ok、blocked=0；CER 0.13035 (31/33/6/537，`digits=hanzi`)；RTF 0.11825 | [EV-ASR-017](../evidence/asr/EV-ASR-017.md) |
| EV-ASR-018 | P4 | P4-V9 `zh-mix` 分次运行（#51，V10 对比输入） | E4（目标机真实链路） | 50/50 ok、blocked=0；CER 0.33671 (86/54/26/493)；RTF 0.11192 | [EV-ASR-018](../evidence/asr/EV-ASR-018.md) |
| EV-ASR-019 | P4 | P4-V9 `zh-proper` 分次运行（#51，V10 对比输入） | E4（目标机真实链路） | 50/50 ok、blocked=0；CER 0.33937 (89/338/4/1270)；RTF 0.08681 | [EV-ASR-019](../evidence/asr/EV-ASR-019.md) |
| EV-ASR-020 | P4 | P4-V10 第二候选同集对比（Paraformer-zh int8 非流式，OQ-12，#52） | E4（目标机真实权重与真实语料） | 同四子集清单/参考/归一化（sha256 `4a7e4abb…`）/计分函数；CER：`zh-base` 0.10056、`zh-num` 0.04655、`zh-mix` 0.21298、`zh-proper` 0.04567（350/350 ok）；delta vs 主候选 −0.0838 ～ −0.2937；流式指标一律 `N/A (non-streaming)` 不可横比；权重 Apache-2.0（DEC-P4-016）；OQ-12 ASR 部分结论见记录 | [EV-ASR-020](../evidence/asr/EV-ASR-020.md) |
| EV-TTS-001 | P5 | P5-V5 LtVox 上游桥接真引擎三声线合成与拒启校验（#60，非 TEST ID） | E4（目标机真实引擎与权重） | 只读 pin `811d669`（Apache-2.0）上游桥接：`DIIS_BUILD_LTVOX_TTS=ON` 构建成功、上游零写入（前后快照一致）、三项强校验各一例拒配 + 阳性对照（ctest `diis_tts_ltvox_reject_tests`）；真引擎三声线各一段中文 16 kHz mono s16le 非零 PCM（126,000/119,200/146,400 B）各恰一次 `segment_done`、零 error；模型缺失/坏 magic/`/tmp` 路径拒启（exit 2）；不宣称 `TEST-TTS-001..007` PASS | [EV-TTS-001](../evidence/tts/EV-TTS-001.md) |
| EV-TTS-002 | P5 | P5-V7 PipeWire 播放链路与背压/generation 底座目标机自测（#62，非 TEST ID） | E4（目标机真实 PipeWire） | `PW_DIRECTION_OUTPUT` 播放 sink + 200 帧逻辑水位门控（快合成 3 场景 `peak_staged=200`、`ring_dropped=0`、帧零丢失）+ 真机 generation 过滤（A→B 切换 99 帧旧代零输出、重放判定幂等）；前沿采样 357–787 次违例 0；终结 `explicit_stop` 如实记录（Stop Accepted≠物理静音：193 帧停止后排空播出）；物理默认 Sink 实时出声链路 + 自建 null-sink monitor 内容判定（440 Hz 主峰 182.2×离带基线、RMS 0.266）；Profile V：默认路由跑前后一致、自建节点残留 0、未触碰 60·61·73；观察：WirePlumber 0.5.14 覆盖全部三种显式目标机制（含 `pw-play --target` 复现）；CI `diis_playback_driver_tests` 10 例、P3 既有 9 例零回归；不宣称 `TEST-TTS-001..007` PASS | [EV-TTS-002](../evidence/tts/EV-TTS-002.md) |
| EV-TTS-003 | P5 | TEST-TTS-001 首包延迟 E4 正式跑分（#63，P5-V8） | E4（目标机全链真引擎实播） | 阈值 p95≤1.0 s 于跑分前 2026-12-26T14:22:47+08:00 冻结生效（DEC-P5-005 一次性窗口，保留 Proposed 值，跑后禁放宽）；真 LtVox+真实客户端+事件流→harness 物理默认 Sink 实播，N=30（frozen corpus `base` 全 30 条，`corpus_sha256 f490f03b…`）`first_audio_ms` p50=3.3 ms、p95=5.22 ms（min 2.25/max 5.58）→ **PASS**；播放链 1888 chunks/11240 帧/112.2 s、dropped=0、underrun=0、前沿违例 0、峰值水位=200 帧、30/30 `segment_done` 零 error；Profile V 路由一致、残留 0；E3/Fake 零混入 | [EV-TTS-003](../evidence/tts/EV-TTS-003.md) |
| EV-TTS-004 | P5 | TEST-TTS-006 输出格式协商与重采样 E4 正式跑分（#63，P5-V8） | E4（目标机真引擎协商+实播） | 24k/48k 各一例协商（格式违例 0）+ 服务出口重采样 + harness 实播：vs 同文本 16k 基准时长误差 **0.0000%/0.0000%**（≤1%，公式 `ceil(N16·L/M)` 精确命中）；引擎确定性探针 sha256 逐字节一致；无变速=包络相关 0.9994/1.0、回采时长比 1.0、参考 ASR 三路转写一致（CER 0.0357 仅旁证）；无杂音客观代理（clipped=0、最长静音 ≤3.7 ms、dropped/underrun=0），主观听感受用户音量 ~5% 限制留人工复核位 → **PASS**；E3/Fake 零混入 | [EV-TTS-004](../evidence/tts/EV-TTS-004.md) |
| EV-TTS-005 | P5 | TEST-TTS-002 暂存缓冲水位 E4 正式跑分（#64，P5-V9） | E4（目标机真引擎实播） | 快/慢三场景（自然速度单段、多段连发注入加速、0.5x 受控 pace 慢供应）全部 `peak_staged≤200`（2.0 s 逻辑水位）且 `ring_dropped=0`；快合成播放欠载=0 硬线成立（564/945 帧零欠载，门控重试 168/336 次帧零丢失）；慢合成欠载 676 个 10 ms 单位如实记录、不设零判（DEC-P5-004 修订口径），供应注入比值 2.00=1/pace 机器复核；三场景 `eof` 正常排空、全段 `segment_done` 零 error、前沿违例 0；Profile V 路由一致、残留 0；E3/Fake 零混入 → **PASS** | [EV-TTS-005](../evidence/tts/EV-TTS-005.md) |
| EV-TTS-006 | P5 | TEST-TTS-004 播放前沿连续采样 E4 正式跑分（#64，P5-V9） | E4（目标机真引擎实播） | harness native 统计接缝（`FrontierMonitor`，主循环 ~5 ms）播放全程连续采样 (submitted, consumed) **2,518 次**（导出逐采样 JSONL，行数与原生计数精确相等，非人工估算）：已消费≤已提交、两前沿单调不减、逐帧输出账本 1,502 行首尾相接且末行 `end_sample` 不越已 stage 边界，三路复核违例 **0**；终值前沿收敛 720,600/720,600 样本；零 error、`ring_dropped=0`、`underrun=0`、`peak_staged=200`；Profile V 路由一致、残留 0；E3/Fake 零混入 → **PASS** | [EV-TTS-006](../evidence/tts/EV-TTS-006.md) |
| EV-TTS-007 | P5 | TEST-TTS-007 双实例段边界切换 E4 正式跑分（#65，P5-V10） | E4（目标机双 OS 进程真引擎实播） | Q18 口径：两独立 OS 进程 LtVox session（ltvox-01/ltvox-02，PID/0700 scratch/ring memfd inode/RSS 全互异，pgrep 确认每 session 独占进程）汇入单条 `pw_stream`，段边界以递增 `playback_generation` 切换（不使用 `explicit_stop`）：`pw_stream` 逐帧输出账本新旧代区间逐对求交**重叠样本=0**（基线/切换中 `cancel()`/切换中 `kill -9` 三轮均 0，80 项机器检查全真）；旧代切换后零输出（首个 gen-2 行后 gen-1 行=0、`discarded_stale_frames×480`=账本断口、`submitted=账本+discarded` 恒等）；注入下零孤儿进程、临时目录零残留、事件流终态唯一（cancel 后零事件零 error；kill 后恰一 `UNAVAILABLE`）；`ring_dropped=0`、`peak_staged=200`、前沿违例 0；Profile V 路由一致、残留 0；无双重发声听测留人工复核位（用户音量 ~5%）；E3/Fake 零混入 → **PASS** | [EV-TTS-007](../evidence/tts/EV-TTS-007.md) |
| EV-AUD-003 | P3 | TEST-AUD-003 Discontinuity | E3（自动化测试） | 消费者阻塞 3 s 后首帧 `discontinuity=true`，二次溢出再标记 | [EV-AUD-003](../evidence/audio/EV-AUD-003.md) |
| EV-AUD-006 | P3 | TEST-AUD-006 Bounded Queue | E3（自动化测试） | 采集环容量 512 有界，PSS 增量 4164 KB ≤ 5 MB | [EV-AUD-006](../evidence/audio/EV-AUD-006.md) |
| EV-AUD-005 | P3 | TEST-AUD-005 Generation 递增（E3 佐证 + E4 目标机） | E3 + E4（本机 Profile V） | Fake 10 循环 + 目标机 PipeWire 10 循环 generation 1→11、旧代接受数=0 | [EV-AUD-005](../evidence/audio/EV-AUD-005.md) |
| EV-AUD-004 | P3 | TEST-AUD-004 Hotplug（Profile V per ADR-017） | E4（本机虚拟节点级） | 10/10 恢复、最大 0.0223 s ≤5 s、旧代接受 0、崩溃 0、默认路由还原、残留 0；Profile U physical USB: NOT COVERED | [EV-AUD-004](../evidence/audio/EV-AUD-004.md) |
| EV-AUD-001 | P3 | TEST-AUD-001 连续采集 30 分钟 | E4（目标机） | 见 [EV-AUD-001](../evidence/audio/EV-AUD-001.md) | [EV-AUD-001](../evidence/audio/EV-AUD-001.md) |
| EV-AUD-002 | P3 | TEST-AUD-002 Sample Cursor 单调 | E4（目标机） | 见 [EV-AUD-002](../evidence/audio/EV-AUD-002.md) | [EV-AUD-002](../evidence/audio/EV-AUD-002.md) |

## Open Questions

| ID | 问题 | 验证方法 | 阻塞 |
|---|---|---|---|
| OQ-01 | 目标设备 OS/PipeWire/声卡/CPU/RAM/GPU | P0 只读调查 | P3 |
| OQ-02 | Chotu 接口、许可证、流式与取消能力 | P0 只读审计（须授权访问仓库） | P5 |
| OQ-03 | CosyVoice 代码与权重许可证 | 读官方仓库与模型卡 | P5 |
| OQ-04 | resumption handle 有效期：指南写 2 小时，旧发布记录称状态保存最长 24 小时 | 查 API reference 并实测 | P9 |
| OQ-05 | 账户实际配额；错误码实际行为 | 控制台记录与 P9 实测 | P9 |
| OQ-06 | 部署地区是否可用 Gemini | 核对可用地区页与条款 | P9 |
| OQ-07 | 使用 PipeWire echo-cancel 还是进程内 WebRTC APM（前者难以观测收敛状态） | P6 双方案 POC | P6 |
| OQ-08 | 经实测低回声的耳机路径能否作为独立保护策略放开自动插话 | ADR + 误触发实测 | P6 |
| OQ-09 | ACP 是否纳入 AgentBackend | 读规范后出 ADR | P11 |
| OQ-10 | audio-worker 实现语言 | P3 前 ADR | P3 |
| OQ-11 | 各延迟与误触发阈值 | P6/P12 实测后冻结 | P6 |
| OQ-13 | 空闲关闭后按需重连的首响时延是否可接受 | P9 实测并与静音保活费用对比 | P9 |
| OQ-12 | 中文 ASR/TTS 选型 | P4/P5 同集对比（ASR 部分已由 `EV-ASR-020` 给出可裁决结论并经 P4-V11 #53 复核确认；TTS 侧口径已定稿于 `docs/21`、待 P5 离线同集实测收口，整体保持 Open） | P5 |

## Open Questions 进展（2026-12-25 设计评审）

- **OQ-01（已关闭，P0 报告正式入档）**：目标设备为 7840HS / Deepin 25 / PipeWire 1.6.4 本机（[ADR-010](../adr/ADR-010-TARGET-PLATFORM-AND-LOCAL-FIRST.md)）。P0 已完成全部只读硬件采集，OQ-01 要求的 OS、PipeWire、声卡（SN6140 Analog，Sink 60/Source 61）、CPU、RAM、GPU 六项均有 E4 实测答案，详见 [硬件能力报告](../evidence/p0/04-HARDWARE-CAPABILITY-REPORT.md)。衍生未决项转风险跟踪：确认无 USB 声卡硬件，经用户批准走 [ADR-017](../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) 修订 `TEST-AUD-004` 验收口径（Profile V 替代、Profile U 物理覆盖缺口保留披露，RK-18），AEC 实际收敛效果待 P3/P6 实测（RK-01）。
- **OQ-02（已关闭，P0 报告正式入档）**：本机 Chotu 使用 LtVox（非 CosyVoice）x86 C++ 引擎，上游源码 Apache-2.0，16 kHz 单声道流式回调，Sink 返回非零中止并返回 `-15`（模型无效 `-14`）。重要补充修正：kit `LtvoxTts` 封装忽略 `request_id`、覆盖进程全局 `acoustic`/`vocoder` 指针且共享全局 arena（同进程多实例不安全，TTS 双实例验收须用独立 OS 进程）；kit 仓库无 `LICENSE` 故 DIIS 不复制其源码、只编译 Apache-2.0 LtVox 上游源码。详见 [源码调查报告](../evidence/p0/02-SOURCE-AUDIT-REPORT.md) 与 [依赖与许可证报告](../evidence/p0/03-DEPENDENCY-AND-LICENSE-REPORT.md)。
- **OQ-10（P1 复核维持结论）**：audio-worker 采用 C++20 与 CMake/Ninja 构建，边界与目录已在 ADR-011 和 `docs/17` 冻结，P1 裁决 ADR-011 Accepted（详见 [ADR-011](../adr/ADR-011-AUDIO-WORKER-LANGUAGE-AND-CHOTU-BOUNDARY.md) 与 [兼容性策略](17-COMPATIBILITY-POLICY.md)）。
- **OQ-07 / OQ-12（P1 接口边界冻结、选型按原计划留后续阶段）**：AEC 接口 `AECProvider` 与插话保护规则已冻结（ADR-004 规则 Accepted），PipeWire echo-cancel vs 进程内 WebRTC APM 留 P6 POC（OQ-07 保持 Open 至 P6）；中文 ASR 流式主链路接口冻结为非流式不可虚标（`docs/17`），具体模型选型对比留 P4/P5（OQ-12 保持 Open 至 P4/P5）。
- **OQ-09（已关闭，P1 复核配置规范落定）**：通用 ACP v1 + Agent Profile 已由 ADR-016 Accepted，Agent Profile 字段与跨用户路径解析规范在 `docs/17` 冻结；`claude-agent-acp` 安装留 P11 入口报批。
- **OQ-03（已关闭，修正前提）**：本机 Chotu 与 CosyVoice 无关，0.3 不默认依赖 CosyVoice。真实许可证风险为 LtVox 权重训练语料含 AISHELL-3（CC BY-NC-ND 4.0）与 kit 仓库缺 `LICENSE` 文件，按非商业研究范围处理（[ADR-010](../adr/ADR-010-TARGET-PLATFORM-AND-LOCAL-FIRST.md)）。P0 已逐项核验（EV-P0-003）：LtVox 引擎源码 Apache-2.0、CMUdict BSD 风格、pypinyin MIT、系统 PipeWire/ALSA/WebRTC/ORT/sherpa 均为宽松许可证，非商业研究范围内无阻断性障碍。
- **OQ-10（已关闭）**：`audio-worker` 语言定为 C++20，`voice-runtime` 为 TypeScript/Node 22+（[ADR-011](../adr/ADR-011-AUDIO-WORKER-LANGUAGE-AND-CHOTU-BOUNDARY.md)）。
- **OQ-09（已关闭）**：ACP 纳入 AgentBackend 且作为主力协议——实现通用 ACP v1 stdio Adapter + 可移植 Agent Profile（Codex 走 `codex-acp`、Claude Code 走 `claude-agent-acp`、CodeBuddy 走原生 `codebuddy --acp`，原生 SDK/app-server 客户端降为偏差兜底），详见 [ADR-016](../adr/ADR-016-AGENT-GATEWAY-ACP-PROFILES.md)（2026-12-25，Q19/Q20）。
- **OQ-12（候选信息更新 + P0 实测存量修正）**：本地 ASR 历史基线依据为 kit ADR-0002 选定的 sherpa-onnx streaming Zipformer zh 14M int8（Chotu 仓库报告 CER clean 13.57% / challenge 32.11%、PSS ~300 MB、RTF ~0.089，属外部仓库历史数据非 DIIS 实测）。**P0 实测发现该 14M 权重原存于 `/tmp` 已随重启清空，但本机持久盘有完整流式中英双语 Zipformer int8（`bilingual-zh-en-int8` 三件套+`tokens.txt` 齐）与 SenseVoice/Paraformer int8 等非流式对比候选**，故 P4 不被权重缺失卡死（14M 复现如需下载另行报批，见 RK-14）。同时 P0 语料盘点发现 Common Voice `test.tsv` **0 行阿拉伯数字、0 行拉丁词**（汉字数字字符 3,538 行/2,072 人），challenge 100 条中 70 条为 TTS 合成，故 `zh-num`/`zh-mix` 子集来源须在 P4 入口裁决（RK-11）。TTS 以 LtVox 为一候选（权重全部在本机就绪，已记录 SHA-256；LtVox 固定权重不假定可重训），与另一候选同集对比。另：**用户已明确授权本机 `/home/chjlxxc/Music/Genshin7.0_CN/中文 - Chinese`（193,353 对 wav+lab，48kHz 为主）可用于训练**——限本机非商业训练与研究，可用于 P4 ASR 领域适配/微调及 `zh-proper` 真人专有名词补充源，以及 P5+ 可训练 TTS 候选的微调语料（使用前须剔除约 8.7% 含游戏脚本变量的文本；音频与衍生权重禁入 git、禁上云、禁分发，见 EV-P0-007 与 RK-19）。
- **OQ-12（P4-V10 同集对比更新，`EV-ASR-020`）**：同四子集清单/参考/归一化/计分下，第二候选 Paraformer-zh int8（非流式，权重 Apache-2.0，DEC-P4-016）CER 全面低于主候选：`zh-base` 0.10056 vs 0.21017、`zh-num` 0.04655 vs 0.13035、`zh-mix` 0.21298 vs 0.33671、`zh-proper` 0.04567 vs 0.33937（delta −0.0838 ～ −0.2937，350/350 解码成功）。但 Paraformer 为非流式，无 partial/endpoint/finalize 语义，流式指标一律 `N/A (non-streaming)` 且**不可与流式主候选横比**（按 `docs/17` 不得包装成伪流式）。**可裁决结论**：流式主链路维持主候选 sherpa-onnx streaming Zipformer `bilingual-zh-en-int8`（唯一满足 `streaming`+`partial_results` 能力契约并经 E4 `TEST-ASR-001/002/003/009` PASS）；Paraformer-zh int8 记为「离线/整段转写可选候选」（如实声明 `streaming: "no"`），是否做「流式主链路 + 离线精转」双后端留 P5/P6 交互体验设计再评估；需要流式高精度则须另行报批下载 streaming Paraformer（本机未装未下载）。OQ-12 含 TTS 选型，ASR 侧数据已落定、OQ-12 整体仍 Open 至 P5 补 TTS 侧。诊断观察（不替代冻结口径数字）：`zh-num` 的 `digits="hanzi"` 对小数/百分号/前导零不等价（5 条受影响），`zh-mix` 逐字母英文输出按词计分放大 insertions（6 条受影响），见 DEC-P4-017。
- **OQ-12（P4-V11 复核确认，2026-12-25）**：ASR 侧结论维持不变——流式主链路维持主候选 sherpa-onnx streaming Zipformer `bilingual-zh-en-int8`（唯一满足 `streaming`+`partial_results` 能力契约且 `TEST-ASR-001/002/003/009` E4 PASS）；Paraformer-zh int8 记为「离线/整段转写可选候选」并如实声明 `streaming: "no"`；是否需要「流式主链路 + 离线精转」双后端留 P5/P6 交互体验设计再评估。DEC-P4-017 两处计分口径交互诊断（`zh-num` 的 `digits="hanzi"` 不等价 5 条、`zh-mix` 逐字母英文输出 6 条）经 V11 复核维持为诊断观察：不更改 V9/V10 已按冻结口径发布的数字（`zh-num` 0.13035/0.04655、`zh-mix` 0.33671/0.21298），是否修订归一化规则须由项目负责人另行决定并记 DEC；OQ-12 整体仍 Open 至 P5 补 TTS 侧。
- **OQ-14（已关闭）**：`explicit_stop_only` 与高风险 Agent 审批的非语音确认入口确定为「仅绑定 `127.0.0.1` 且用 0600 token 鉴权的本地 Web 控制台 + 等价本地 CLI」，共用 `playback.explicit_stop` 与 `agent.approval_decision` 内部命令（[ADR-013](../adr/ADR-013-LOCAL-CONTROL-AND-APPROVAL-UI.md)）；P3 先用 CLI 内核，Web 控制台在 P6 前补齐、P11 扩展审批视图。
- **OQ-12 TTS 侧规格基线（2026-12-26，`/grill-with-docs` 确认，仍 Open 待实测）**：主候选确定为上游 LtVox `811d669` 固定权重（3 固定声线 `ltvox-01/02/03` + `style` 0–3，不做克隆/微调，`rate` 仅 `1.0` 记 DEC-P5-001 偏差）；第二真实候选选定并获下载批准 `vits-melo-tts-zh_en`（MIT，无需 `espeak-ng-data`），用本机 sherpa 1.13.8 `OfflineTts` 做离线同集对比（不进实时链路与 007），收口口径冻结于 [docs/21](21-CHINESE-TTS-QUALITY-SPEC.md)（首包/RTF 分表、参考 CER 只作相对对比并披露裁判底噪、响度归一盲听可懂度 MOS 目标线 ≥3.5、自建文本集防 RK-11 循环自证）。Genshin 语料不在 P5 训练（RK-19）。P5 实测与盲听完成并出报告前，OQ-12 保持 Open。

- **LLM 路线决策（Q11/Q15/Q17，记入 ADR-014）**：弃用 Lemonade 常驻本地 LLM，默认 LLM 走本地回环上的 Magpie 网关（`location: "cloud"`、`needs_network: true`）；`model` 不设代码默认值，须由用户手动配置，缺失拒启。OQ-12 的 TTS 双实现验收口径按 Q18 明确：`TEST-TTS-007` 用两个独立 TTS 实例（或实例 + Mock 故障注入）验证无重叠切换，第二真实引擎选型对比留在 P5 同集评估。
