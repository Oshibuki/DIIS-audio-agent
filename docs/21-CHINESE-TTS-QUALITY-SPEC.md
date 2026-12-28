# 中文 TTS 音质评估规范

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [原则与证据等级](#原则与证据等级) · [评测文本集构成](#评测文本集构成) · [合成参数矩阵](#合成参数矩阵) · [指标定义](#指标定义) · [盲听规程与响度归一](#盲听规程与响度归一) · [第二真实候选（MeloTTS）下载与离线评估规格](#第二真实候选melotts下载与离线评估规格) · [测试到证据的映射](#测试到证据的映射) · [报告口径（TTS 性能与音质报告必含表）](#报告口径tts-性能与音质报告必含表) · [运行隔离与清理纪律](#运行隔离与清理纪律) · [不入库与授权边界](#不入库与授权边界)


## 范围


本文冻结 P5 中文 TTS 音质、首包延迟、语速因子（RTF）与可懂度参考指标的评估口径，用于产出「音质评估规范 + 听测与首包实测报告」并收口 OQ-12 的 TTS 侧选型。**未按本文口径测得的数字不得写入 TTS 音质报告**，不同轮次结果不可混比。

进程与契约边界见 [TTS Provider 设计](20-TTS-PROVIDER-DESIGN.md)，裁决见 [ADR-020](../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md)。P5 规格基线于 2026-12-26 经 `/grill-with-docs` 确认；当前所有指标均未实测，状态 `PLANNED`/`NOT RUN`。

## 原则与证据等级


1. **E3 与 E4 分道**：CI/沙箱（`FakeTtsEngine` 或 `MockTtsProvider`）只验证协议、revision、取消、超时与状态机（E3），**禁止产出任何首包延迟、RTF、CER 或 MOS 数字**。`TEST-TTS-001/002/004/006/007` 的正式判定只接受目标设备真实引擎（`LtVoxEngine` + 真实权重 + 真实 PipeWire 输出）实测的 E4 证据。
2. **阈值冻结纪律**：`docs/11` 中标注 `Proposed` 的阈值（`TEST-TTS-001` 首包 p95 ≤ 1.0 s）在本规范与 `docs/11` 定稿后视为 **Proposed 已冻结候选值**；允许在正式 E4 验收跑分前，经首轮 smoke（非验收轮）暴露明显偏离后由项目负责人一次性确认调整并记录于 `lifecycle/P5/04`，随后标记为 **Frozen**。**一旦正式验收跑分开始，绝不因未达标而放宽阈值**；若实测不达标，如实记 `FAIL` 并按门禁规则处理。
3. **CER 只作相对参考**：合成语音经 ASR 转写的 CER 受「裁判 ASR 自身误差底噪」与「TTS 发音偏移」双重影响，**绝不单独作为音质 PASS/FAIL 判据**，也不等于真人听感错误率。音质主观裁决以盲听 MOS 与听测记录为主，CER 只用于同集候选间相对比较和筛查「整句崩坏/漏读」异常。

## 评测文本集构成


评测文本为**纯自建中文文本**（JSON 清单随仓库入库，如 `evidence/tts/corpus/` 下的清单文件，只含文本与元数据，不含音频）。不使用 RK-11 中曾用于 ASR challenge 的那批 LtVox 合成音频的源文本（避免 TTS→ASR 循环自证），不引用 Genshin 语料文件入库，也不将 Genshin 语料用于 P5 训练。

| 子集标识 | 建议条数 | 内容构成 | 测什么 |
|---|---|---|---|
| `base` | 30 | 日常口语短句与中长句（长度覆盖 6–40 汉字，含长句与带逗号多子句） | 基础流畅度、长句稳定性与首包延迟 |
| `num` | 30 | 数量、日期、时间、序号、百分比、电话号码等表达（参考文本**统一用汉字数字字面书写**，如「下午三点十五分」「百分之十二点五」） | 数字/量词发音可懂度，避免数字互转计分歧义（吸取 P4 DEC-P4-017 教训） |
| `mix` | 30 | 中英混读日常技术句（常见英文词如 `agent`、`model`、`token`、`PipeWire` 等，每句 1–3 个英文词） | 中英切换自然度与英文词发音完整性 |
| `proper` | 30 | 常见多音字词组与中文人名/地名/常见专有名词（如「行长」「重庆」「音乐」「重载」等） | 多音字误读与专有词清晰度 |

- 总量建议 120 条，至少 100 条；条数不足或删减须在清单 `selection.notes` 如实说明原因，不得事后删去识别差的句子。抽选/编写种子固定写入清单 `selection.seed`，清单附 `sha256` 并在所有候选报告中引用同一 `sha256`。
- **英文词 OOV 预检**：`mix` 子集定稿前，对第二候选 MeloTTS 的 `lexicon.txt` 做词表覆盖检查；不在词表内的英文词在**正式评估前**替换为词表内常见词（替换记录写入清单 `notes`），确保两候选跑同一份文本且差异来自合成而非词表缺失。LtVox 对词表外英文词的 fallback 是逐字母拼读（上游 `text8.h` 注明），属已知行为，报告如实披露。

## 合成参数矩阵


| 候选 | 角色 | 参数矩阵 | 采样率与后端 |
|---|---|---|---|
| LtVox（主候选） | 实时 Provider 正式验收 + 离线音质矩阵 | `voice_id`：`ltvox-01`（男）、`ltvox-02`（女）、`ltvox-03`（女）；`style`：主测 `1`（natural），另对 `0`（bright）/`2`（clear）/`3`（joyful）做全量离线首包/RTF/CER 扫描以选择各声线推荐 style | 原生 16 kHz mono s16le；正式验收经 `LtVoxEngine` 服务 |
| MeloTTS `vits-melo-tts-zh_en` | 第二真实候选（**仅离线同集评估**，不进实时链路/007） | 单声线（`sid=0`），默认语速 | 原生 44.1 kHz；本机 sherpa-onnx 1.13.8 C API `OfflineTts`（`model` + `tokens` + `lexicon` + `dict`，无需 `espeak-ng-data`） |

- LtVox 离线矩阵允许在关闭实时背压的正常文件输出模式（`tts_offline` 工具或 harness 离线模式）产出 WAV，但**首包延迟正式指标只从实时 `TtsServiceProvider` + `LtVoxEngine` 进程链路测量**；离线文件模式的启动到首样本耗时单独标为 `offline_first_chunk_ms`，不得与实时首包延迟混称。
- MeloTTS 离线指标标为 `rtf_mode=offline`（整段合成耗时），不与流式首包延迟横向比较（与 `docs/19` 对非流式候选的处理原则一致）。MeloTTS 若记录「生成首个可播块」不可得，则首包列填 `N/A (offline candidate)`。

## 指标定义


| 指标 | 精确定义 | 用于 |
|---|---|---|
| 首包延迟（`first_audio_ms`） | 从 TS 客户端调用 `speak(segment)`（发起合成请求的时刻，monotonic 时钟）到收到该 segment 第一个非空 `TtsEvent.audio` 事件的时延（毫秒）。报告每声线/子集的 p50 与 p95（分位数插值方法复用 `scripts/acceptance/asr_metrics.py` 的统计约定） | `TEST-TTS-001` 硬判据（p95 ≤1.0 s，Proposed 冻结规则见上） |
| 服务端首块延迟（`service_first_chunk_ms`，辅助诊断） | TTS 服务收到 `tts.speak` 至首块 PCM 写入 ring 的时延，用于拆解 IPC 与引擎耗时 | 诊断附列，不作 001 主判据 |
| 首帧写入设备时延（`first_sink_ms`，辅助诊断） | `speak()` 至首帧样本写入 PipeWire buffer 的时延 | 播放链路诊断附列 |
| RTF（实时路径） | 实时 `speak` 流下，服务端该 `attempt_id` 合成总耗时（不含人为播放等待）/ 产出 PCM 音频总时长；报告均值与 p95 | 音质与性能报告（`rtf_mode=online_synth`） |
| RTF（离线候选） | 离线合成墙钟耗时 / 输出 WAV 音频时长 | MeloTTS 与 LtVox 离线对比（`rtf_mode=offline`） |
| 参考 CER | 用 P4 已验收的 sherpa 流式 Zipformer 主模型（`bilingual-zh-en-int8`）对合成 PCM 转写：音频统一转 16 kHz mono s16le 后按 `docs/19` 实时或 `rtf_mode=offline` 喂入（本规范 CER 采用 `rtf_mode=offline` 识别模式并在报告注明）。归一化复用 `scripts/acceptance/asr_normalize.py` 去标点与空白、英文小写，`digits="keep"`（因参考文本数字已汉字化，禁止再启 `hanzi` 转换）。计分复用 `scripts/acceptance/asr_metrics.py` 的 CER（`(S+D+I)/N`） | 同集候选横向参考 + 异常筛查，报告 CER 均值/中位数与最差 5 条明细 |
| 缓冲与欠载/丢弃 | 每 10 ms 采样一次 staging 驻留帧数换算秒数（峰值 ≤2.0 s）；欠载次数（消费者需帧但环空）与 `FrameRing::dropped()` 增量 | `TEST-TTS-002` |
| Submitted Frontier 违例 | 每次读取检查「已消费前沿 ≤ 已提交前沿」且两次读取之间前沿不倒退；统计违例次数 | `TEST-TTS-004` |
| 时长误差 | `abs(实际输出 PCM 时长 - 期望音频时长) / 期望音频时长`，期望时长由同一 16k 原始 PCM 样本数 / 16000 计算；24k 输出样本数 / 24000、48k 输出样本数 / 48000 应与 16k 期望时长一致 | `TEST-TTS-006`（≤1%） |
| 切换重叠样本数 | 统计写入 PipeWire buffer 的样本序列中旧 `playback_generation` 与新 `playback_generation` 在同一输出时间区间内重叠的样本数（消费者输出日志逐帧核对） | `TEST-TTS-007`（=0） |
| 盲听 MOS | 见下节 | 音质报告与 OQ-12 主主观指标 |

## 盲听规程与响度归一


1. **盲听样本集**：覆盖 3 个 LtVox 声线（各取其推荐 style）与 MeloTTS，从 4 个子集各抽取固定子集（每子集 8–10 条，共 32–40 条基准文本），每条基准文本由每个候选各生成 1 份样本，组成平衡盲测包（每位听评人听同一组候选同文本对照，打乱顺序）。样本不足时如实说明条数。
2. **响度归一**：为消除响度差异带来的主观偏置，所有用于盲听的 WAV 统一做 RMS 能量归一到 **−20 dBFS** 并限制峰值 **≤ −1 dBFS**（优先线性增益调整；若线性增益导致超峰值，则采用软限幅并记录被限幅条数，限幅条数超过 10% 时调低该样本增益重归一）。采样率可保留各候选原生采样率（听测直接播放无损 WAV），或统一重采样到 48 kHz 播放（报告注明归一方式与脚本 SHA-256）；**禁止把归一后的 WAV 回用于 CER 计算**（CER 用未加限幅的 16 kHz 原始重采样 PCM）。
3. **评分方式**：盲测播放时不显示候选名与参数（文件名随机编码，映射表仅评分结束后揭示）。每条样本给「清晰可懂度（1=完全听不懂 … 5=完全清晰自然易懂）」1–5 整数分；同时可附「自然度」1–5 分作观察项（不设通过线，仅作参考）。
4. **可接受线**：主候选 LtVox 在选定主用声线/推荐 style 上的**清晰可懂度 MOS ≥ 3.5** 为音质可接受线（平均 MOS，同时披露各声线最低分与 ≤2 分「不可懂」样本清单与根因）。若主推荐声线未达 3.5 但其他声线达到，报告如实建议主用声线调整；若所有声线均低于 3.5，必须在 P5 门禁材料中显式标为音质未达预期项，由项目负责人决定按偏差放行（记录 DEC）或要求整改，**严禁隐藏低分样本或把均值四舍五入到 3.5**。

## 第二真实候选（MeloTTS）下载与离线评估规格


- **包与许可证**：`vits-melo-tts-zh_en`（上游 MyShell MeloTTS，sherpa-onnx 官方预转换包），模型权重许可证 **MIT**（包内附 `LICENSE` 文件），与 P5 非商业研究范围兼容（RK-04 主要约束来自 LtVox 训练语料 AISHELL-3，本候选无此限制）。
- **下载与存放**：下载 URL `https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/vits-melo-tts-zh_en.tar.bz2`（约 159.5 MiB，解压后约 180 MiB）。存放于仓库外持久目录 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/models/tts/vits-melo-tts-zh_en/`（不存在 `/tmp`），已获用户在本轮质询中的下载批准。解压后保留包内 `LICENSE`，计算 `model.onnx` 与压缩包 SHA-256 写入评估报告。
- **推理工具**：独立离线评估小工具（例如 `native/services/tts-ltvox/eval/` 下独立目标或 `scripts/acceptance/` 调用的工具，默认不编入 CI 目标），直接链接本机 sherpa-onnx **1.13.8** `libsherpa-onnx-c-api.so`（使用现有 `SherpaOnnxOfflineTtsVitsModelConfig`，传 `model`/`tokens`/`lexicon`/`dict_dir`，`num_threads` 固定为与服务推理对比时记录的值，建议 `num_threads=1` 保证同负载口径可比，若用默认 2 线程须写明）。工具只读模型目录与文本清单，输出 WAV（落盘到仓库外持久证据目录）与逐条耗时 JSON。

## 测试到证据的映射


P5 证据记录存放于 `evidence/tts/`（证据 Schema 如需存放于 `evidence/tts/*.schema.json`，遵守 `AGENTS.md` 新证据 Schema 位置约定；**证据 ID 在实测分配时创建文件并登记 `docs/13` Evidence Ledger，规格阶段不预造编号或空壳文件**）。

| 测试 / 评估项 | 环境 | 度量与工具（计划路径） | 证据要求 |
|---|---|---|---|
| `TEST-TTS-001` Streaming | 目标设备 E4 | 实时 `LtVoxEngine` 逐段 `speak`，统计 `first_audio_ms` p50/p95 | p50/p95 数字、样本数、Proposed/Frozen 阈值值与实测对照；E4 标记 |
| `TEST-TTS-002` Staging Buffer | 目标设备 E4 | 快/慢合成两种场景分别记录 staging 峰值驻留（秒）、`dropped`、欠载次数与背压次数 | 快合成：≤2.0 s、欠载=0、`dropped`=0；慢合成：≤2.0 s、`dropped`=0、欠载如实记录 |
| `TEST-TTS-003` Revision | CI/开发机 E3 | 未提交窗口发更高 revision，统计旧 revision 提交播放/事件流的 `audio` 与完成事件数；另测已发 `audio` 后改 revision 被拒 | 旧 revision 块提交数=0；已发音频后改 revision 拒绝且原 segment 不受影响 |
| `TEST-TTS-004` Submitted Frontier | 目标设备 E4 | 播放中高频读取提交前沿与消费前沿，统计单调性/越界违例 | 违例=0；前沿曲线摘要 |
| `TEST-TTS-005` Cancel | CI/开发机 E3 | 合成中调用 session `cancel()`，断言 resolve 后零后续 `TtsEvent`；注入非取消 `-15` 验证映射 `UNAVAILABLE` | 后续事件=0；两类返回码路径行为测试均过 |
| `TEST-TTS-006` Audio Format | 目标设备 E4 | `open` 分别协商 24k/48k `s16le` mono 输出并播放，按原始 16k 样本数核对输出时长误差 | 24k 与 48k 两路时长误差均 ≤1%；无变速听感确认 |
| `TEST-TTS-007` TTS 切换 | 目标设备 E4 | 两个独立 OS 进程 LtVox session（如 `ltvox-01` 与 `ltvox-02` 配置）做段边界切换，消费者逐帧记录写入 `pw_stream` 的 generation | 输出重叠样本数=0，无重叠播放听测复核（Q18 双独立实例口径） |
| 音质与第二候选评估（非 Test ID） | 目标设备（离线 + 盲听） | 首包/RTF/参考 CER 表、MeloTTS 同集对比、盲听 MOS 与自然度观察项 | 完整分表数据与 OQ-12 TTS 侧结论；标注「非 TEST ID 评估证据」 |

CI 侧只用 `FakeTtsEngine` 与 `MockTtsProvider`（对 `mock-tts.ts` 的 `final=false` 不发 `segment_done` 对齐后）跑协议与状态机测试，**不得**在 CI 报告中填写首包延迟阈值通过、RTF 或 CER/MOS 数字。

## 报告口径（TTS 性能与音质报告必含表）


1. **测试验收总表**：`TEST-TTS-001..007` 的状态、Evidence ID（实测分配后填）、等级（E3/E4）、关键数字与判据对照；Proposed 阈值是否已冻结的说明。
2. **首包与性能表**：按声线与子集列出 `first_audio_ms` p50/p95、`service_first_chunk_ms`、实时 RTF、进程 PSS 峰值与 RSS HWM、采样时长与条数。
3. **格式与切换表**：24k/48k 时长误差实测值、切换重叠样本数、`discarded_stale_frames` 计数与 `explicit_stop` 停播行为记录（如实说明 Stop Accepted ≠ Physical Silence）。
4. **可懂度与参考 CER 表**：各声线/子集 CER（附 `normalizer_sha256`、ASR 模型标识与 CER 只作相对参考的声明），附最差 5 条转写对照文本。
5. **盲听 MOS 表**：各声线/候选的可懂度 MOS 均值、最低分、自然度观察分、盲听样本人数（含项目负责人本人听评）与限幅记录。
6. **第二候选同集对比表**：LtVox 主候选与 MeloTTS 在**同一清单 sha256、同一归一化、同一 ASR 裁判**下的 CER 与 RTF 对比；首包/流式不可比处填 `N/A (offline candidate)`，不得横比；附许可证与大小来源。
7. **OQ-12 TTS 侧结论与缺口**：给出 0.3 阶段主 TTS 推荐结论（声线、style、适用场景）、语速 `rate` 不支持的限制披露、未测项与是否建议后续阶段引入第二实时 TTS 实现。

## 运行隔离与清理纪律


- **评估与实时 E4 严格串行**：先跑 CI/E3；再跑离线矩阵（LtVox 各声线与 MeloTTS 离线产出与 CER）；MeloTTS 离线评估与 LtVox 离线评估可先后运行但**均不得在实时 E4（001/002/004/006/007）进行期间运行**。实时 E4 开始前脚本检查自建评估进程已退出并记录 1 秒平均 CPU load 与各 TTS 进程 RSS 快照。
- **PipeWire 安全边界**：E4 脚本绑定稳定 `node.name`（SN6140 Analog 运行时经 `pw-dump`/`wpctl` 查询其 `node.name`，禁写死数字 ID），只向该 Sink 做输出播放；不创建、卸载或修改任何他人音频节点，不触碰 Source 61 与他人 `null-sink`（73）。若记录路由快照用于前后对照，跑后在 `trap` 中校验默认 Sink/Source 未发生持久改变。
- **清理**：所有脚本退出路径（含 `SIGINT`/`SIGTERM`/`trap`）回收自建 `diis-tts-ltvox-service`、native 播放驱动与离线评估进程，删除自建的 socket/ring 临时目录（0700）与临时管道；WAV 大文件与模型权重留持久盘且不入 git。

## 不入库与授权边界


- 所有合成 WAV/PCM、MeloTTS 模型权重、`espeak`/`dict` 模型文件、Genshin 相关文件一律**不入 git**（仓库仅收文本清单、脚本、JSON 指标与 Markdown 证据报告）。
- LtVox 权重训练语料含 AISHELL-3（CC BY-NC-ND 4.0），全项目限**本机非商业研究**（ADR-010 / RK-04）；TTS 性能与音质报告头部必须保留非商业研究范围声明，不得宣称可商用交付。
- MeloTTS 包内 MIT LICENSE 在解压目录保留，报告中引用其许可证名称与来源 URL。
