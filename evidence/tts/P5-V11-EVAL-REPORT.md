# P5-V11 中文 TTS 音质与第二候选离线评估报告（自动化部分骨架）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围与声明](#范围与声明) · [评测文本集](#评测文本集) · [LtVox 自动跑批](#ltvox-自动跑批) · [MeloTTS 第二候选](#melotts-第二候选) · [参考 CER](#参考-cer) · [响度归一与盲听包](#响度归一与盲听包) · [盲听 MOS（留 #67）](#盲听-mos留-67) · [OQ-12 TTS 侧（留 #67）](#oq-12-tts-侧留-67) · [复现方式](#复现方式)

## 范围与声明

- 本报告覆盖工单 #66 的**纯自动化**部分：冻结评测文本集、LtVox 三声线离线跑批、MeloTTS 离线同集评估、参考 CER、响度归一与盲听包生成。人工盲听 MOS 与 OQ-12 选型结论留给 #67（P5-V12），本报告不预写结论。
- **非商业研究范围声明**（docs/21）：LtVox 权重训练语料含 AISHELL-3（CC BY-NC-ND 4.0），全项目限本机非商业研究（ADR-010 / RK-04），本报告不构成商用交付宣称。
- MeloTTS 第二候选为 MyShell.ai `vits-melo-tts-zh_en`（sherpa-onnx 官方预转换包），许可证 **MIT**（包内 LICENSE 保留于解压目录），来源 URL 见「MeloTTS 第二候选」节。
- 本切片全部为**离线评估口径**（`rtf_mode=offline`）：不产出 TEST-TTS-001..007 任何首包/流式判定数字；离线文件模式耗时只作 `offline_first_chunk_ms`/整段 RTF 参考，不与实时首包混称（docs/21 §合成参数矩阵）。

## 评测文本集

- 清单：`evidence/tts/corpus/tts-eval-corpus.json`（仅文本与元数据，不含音频）；总数 **120** 条，`base` 30 / `num` 30 / `mix` 30 / `proper` 30。
- 清单 `corpus_sha256` = `f490f03ba9c074aefb8f14aac4a83cf4d583882d851535a75f6bc5efd47d1a7c`，全部候选批与 CER 报告引用同一哈希。
- 种子 `selection.seed = 20261226`；清洗规则：剔除 `#` 前缀注释行与 `{NICKNAME}` 类变量行、空白折叠；可复现性由 `scripts/acceptance/tts-eval-build-corpus.py --check` 与 `tests/python/test_tts_corpus.py` 断言（字节级再生成一致）。
- 文本全新自建，未复用 P4 ASR 测试源文本/RK-11 语料（单测含逐字与归一化交集去重断言）。

## LtVox 自动跑批

| 声线 | 条数(ok/总) | 音频时长(s) | 离线合成耗时(s) | 平均 RTF(offline) | 清单 |
|---|---|---|---|---|---|
| ltvox-01（style=1） | 120/120 | 437.8 | 4.7 | 0.01062 | `evidence/tts/raw/ltvox-01-batch.json` |
| ltvox-02（style=1） | 120/120 | 434.5 | 4.6 | 0.01064 | `evidence/tts/raw/ltvox-02-batch.json` |
| ltvox-03（style=1） | 120/120 | 513.6 | 5.3 | 0.0103 | `evidence/tts/raw/ltvox-03-batch.json` |

主测 style 取 `1`（natural，spec/issue-66 口径）；「推荐 style」的量化依据自修复轮起由 style 0–3 全量扫描表（下节）支撑——性能维度四 style 等价，主观维度归 CER（#67 可补）与盲听 MOS（#67）。

- 跑批总墙钟 15.0 s（串行、无并发，docs/21 §运行隔离）；输出 WAV（16 kHz mono s16le）在持久盘 `<EVAL_ROOT>/ltvox/wav/<voice_id>/`，不入库。
- 权重固定：上游 pin `811d669b07eebcf96c9ad2b72fa022823eeef1c5`（只读、无训练/微调），各 blob SHA-256 记录于三份批清单 `weights[]`。

| blob | 字节 | SHA-256(前16) | magic |
|---|---|---|---|
| `acoustic.shared` | 867820 | `c3d56b0296962ee8…` | `LV16U002` |
| `vocoder16.bin` | 135792 | `043e487403eeed85…` | `N16V32V1` |
| `speech16.lex` | 1278993 | `7a82455a7cdc9c6d…` | `CH8LEX01` |
| `01.spk` | 12784 | `72fa104c97ad0ee5…` | `LV16S201` |
| `02.spk` | 12784 | `1f7e45126250daef…` | `LV16S202` |
| `03.spk` | 12784 | `29e865bc05652e56…` | `LV16S203` |
- 合成接缝：`diis-ltvox-selfcheck`（#60/EV-TTS-001 已验收 CLI 面），每句一进程串行；`synth_ms` 为整句墙钟（含一次性引擎 init），属离线口径。

### style 0/2/3 全量离线扫描（评审修复轮 P2-11 补跑）

docs/21 §合成参数矩阵要求「另对 `0`/`2`/`3` 做全量离线首包/RTF/CER 扫描以选择各声线推荐 style」。本轮以同一 ltvox-batch 工具链补齐三 style × 三声线 × 120 句（`style<N>` 独立泳道，style=1 主泳道产物未动；清单经 `tts-batch-manifest.schema.json` 校验入库 `evidence/tts/raw/ltvox-<nn>-style<N>-batch.json`，WAV 落持久盘 `<EVAL_ROOT>/ltvox/wav/<voice>/style<N>/` 不入库）：

| 声线/style | 条数(ok/总) | 音频时长(s) | 离线合成耗时(s) | 平均 RTF(offline) | 清单 |
|---|---|---|---|---|---|
| ltvox-01 style0 | 120/120 | 412.39 | 4.38 | 0.01062 | `ltvox-01-style0-batch.json` |
| ltvox-01 style2 | 120/120 | 457.14 | 5.01 | 0.01096 | `ltvox-01-style2-batch.json` |
| ltvox-01 style3 | 120/120 | 412.40 | 4.30 | 0.01043 | `ltvox-01-style3-batch.json` |
| ltvox-02 style0 | 120/120 | 428.81 | 4.48 | 0.01045 | `ltvox-02-style0-batch.json` |
| ltvox-02 style2 | 120/120 | 452.13 | 4.63 | 0.01024 | `ltvox-02-style2-batch.json` |
| ltvox-02 style3 | 120/120 | 409.13 | 4.26 | 0.01042 | `ltvox-02-style3-batch.json` |
| ltvox-03 style0 | 120/120 | 498.64 | 5.12 | 0.01027 | `ltvox-03-style0-batch.json` |
| ltvox-03 style2 | 120/120 | 528.80 | 5.24 | 0.00992 | `ltvox-03-style2-batch.json` |
| ltvox-03 style3 | 120/120 | 483.15 | 4.91 | 0.01016 | `ltvox-03-style3-batch.json` |

- **口径与边界（如实）**：扫描为离线文件模式（`rtf_mode=offline`），耗时列即 docs/21 矩阵的离线首包/RTF 参考维度——四 style 全量 120/120 零失败、平均离线 RTF 0.0099–0.0110 同量级（引擎在全部 style 下 ≫1× 实时），即 **style 间不存在可测的性能/成功率差异，推荐 style 的取舍得由主观可懂度（CER/MOS）而非成本决定**；style 间逐条音频时长差反映引擎风格本身的语速变化（如 style2 音频整体更长）。
- **style 间 CER 对比未随本轮产出**（本轮工单范围定义为「复用 ltvox-batch 工具链全量扫描 + 清单 schema 校验」，盲听包按主 style=1 备料）：docs/21 矩阵的 CER 维度已于 **#67/P5-V12 定稿轮补跑完成**（1080 条全量，`--style` 泳道，`raw/cer-ltvox-<nn>-style<N>.json`×9），数字与结论见 [P5-V12-QUALITY-REPORT.md](P5-V12-QUALITY-REPORT.md) §表4；当时记为已披露缺口而非隐去结果，现已闭合。

### 服务出口 24k/48k 参数矩阵（评审修复轮 P2-11 补跑）

#66 What-to-build 的「LtVox 三声线 ×（16k/24k/48k）参数矩阵」经真实 `diis-tts-ltvox-service` 出口协商批量补跑（`scripts/acceptance/tts-eval-service-matrix.ts`：每声线开一条协商链路，120 句逐段合成落 WAV；16k 为同 session 参考泳道，24k/48k 期望样本数按确定性重采样公式 `ceil(N16·L/M)` 逐条断言）：

| 声线@rate | 条数(ok/总) | 音频时长(s) | 时长误差上限 | 协商格式违例 | 平均 RTF(offline) | 清单 |
|---|---|---|---|---|---|
| ltvox-01@16000 | 120/120 | 437.874 | —（参考） | 0 | 0.00959 | `ltvox-01-svc16000-batch.json` |
| ltvox-01@24000 | 120/120 | 437.874 | **0.0000%** | 0 | 0.01055 | `ltvox-01-svc24000-batch.json` |
| ltvox-01@48000 | 120/120 | 437.874 | **0.0000%** | 0 | 0.01123 | `ltvox-01-svc48000-batch.json` |
| ltvox-02@16000 | 120/120 | 434.518 | —（参考） | 0 | 0.0096 | `ltvox-02-svc16000-batch.json` |
| ltvox-02@24000 | 120/120 | 434.518 | **0.0000%** | 0 | 0.01044 | `ltvox-02-svc24000-batch.json` |
| ltvox-02@48000 | 120/120 | 434.518 | **0.0000%** | 0 | 0.01123 | `ltvox-02-svc48000-batch.json` |
| ltvox-03@16000 | 120/120 | 513.641 | —（参考） | 0 | 0.00941 | `ltvox-03-svc16000-batch.json` |
| ltvox-03@24000 | 120/120 | 513.641 | **0.0000%** | 0 | 0.01041 | `ltvox-03-svc24000-batch.json` |
| ltvox-03@48000 | 120/120 | 513.641 | **0.0000%** | 0 | 0.01122 | `ltvox-03-svc48000-batch.json` |

- 三泳道逐声线音频总时长与主 style1 离线批完全一致（437.874/434.518/513.641 s = 离线批 437.8/434.5/513.6 s 同值），24k/48k 时长误差逐条为精确 0（`ceil` 公式精确命中，docs/21 ≤1% 硬线全绿、协商格式违例 0）；矩阵汇总见 `evidence/tts/raw/ltvox-svc-matrix-run-index.json`。
- **CER 不适用（记 DEC-P5-009）**：24k/48k 输出是同一 16k 确定性合成的服务出口重采样（无损确定性上采样），重打 CER 只是让同一信号绕重采样取道再测一遍，矩阵断言口径即「仅时长/格式」；听感差异筛查归 006 E4（已 PASS）与盲听（#67）。

## MeloTTS 第二候选

- 包：`vits-melo-tts-zh_en.tar.bz2`，来源 `https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/vits-melo-tts-zh_en.tar.bz2`；压缩包 SHA-256 `826530766943389dad1512371db97997f51676922039268178105d79b5db8217`（167218472 字节，约 159.5 MiB）；`model.onnx` SHA-256 `bf30582eb1b012250a35b1a4a80e7dfbcf8485e7bb9de0d95efbbeef0e4ad86d`（170429550 字节）。
- 许可证：MIT（`Copyright (c) 2024 MyShell.ai`），LICENSE 文件保留在解压目录（持久盘 `<XDG_DATA_HOME>/diis/models/tts/…`，不入 git）。
- 推理：sherpa-onnx 1.13.8 C API OfflineTts (VITS config)，num_threads=1；无需 espeak-ng-data；原生 44100 Hz。
- mix 子集 OOV 预检（定稿前）：检查 31 词（unique 30），`lexicon.txt`（SHA-256 `7236884b02435ac5…`，195828 条目）内 OOV **0** 个；记录见 `evidence/tts/raw/melotts-oov-check.json`。LtVox 对词表外英文词按上游 `text8.h` 逐字母拼读，属已知行为。
- 离线同集合成：120/120 条成功，音频 415.2 s，合成 246.5 s，平均 RTF(offline)=0.59379（sid=0、speed=1.0、num_threads=1，规则 FST 未启用——冻结清单无阿拉伯数字）；首包延迟列 `N/A (offline candidate)`。
- 仅评估用途：不接入实时链路、不参与 TEST-TTS-007（DEC-P5-006）。

## 参考 CER

- 裁判链：P4 已验收 `diis-asr-service --engine sherpa`（模型 `bilingual-zh-en-int8`，num_threads=2） + `diis-asr-harness --pace offline`；音频统一 16 kHz mono s16le（LtVox 原生直通、MeloTTS ffmpeg 重采样；归一化后盲听 WAV 不回喂 CER）。
- 归一化/计分复用 `scripts/acceptance/asr_normalize.py`（`normalizer_sha256 = 4a7e4abbb2dc3fd2efde369e400f745d165fdec2c798f92073428347523e0dc1`）、`asr_metrics.py`（`d6558024eb9b0983…`），`(S+D+I)/N`，`digits="keep"`。

| 候选 | n | CER 均值 | 中位数 | p95 | 最大 | base | num | mix | proper |
|---|---|---|---|---|---|---|---|---|---|
| ltvox-01 | 120 | 0.1328 | 0.1111 | 0.3343 | 0.4 | 0.1036 | 0.1042 | 0.2028 | 0.1207 |
| ltvox-02 | 120 | 0.1259 | 0.1176 | 0.3079 | 0.4444 | 0.1052 | 0.0832 | 0.1721 | 0.1432 |
| ltvox-03 | 120 | 0.1153 | 0.0678 | 0.3333 | 0.6667 | 0.0902 | 0.0685 | 0.1828 | 0.1198 |
| melotts | 120 | 0.2752 | 0.25 | 0.5714 | 0.75 | 0.2481 | 0.1898 | 0.3727 | 0.2903 |

> **声明（docs/21 §原则3）**：CER 受裁判 ASR 自身误差底噪与 TTS 发音偏移双重影响，仅作**同一清单（同一 corpus_sha256）、同一归一化、同一 ASR 裁判**下的候选间相对比较与整句崩坏/漏读筛查；不单独作为音质 PASS/FAIL 判据，不写入验收标准。数字口径为离线整段识别（rtf_mode=offline）。

### ltvox-01 最差 5 条对照

| id | 子集 | CER | 参考文本 | ASR 转写 |
|---|---|---|---|---|
| tts-mix-007 | mix | 0.4000 | 缓冲区太小，buffer 里的数据写得特别慢。 | 缓冲区太小八分你的数据写的特 |
| tts-mix-015 | mix | 0.4000 | 数据量太大，sample 先只取一半来做实验。 | 数据量太大 SIL跑偏只取一半来 |
| tts-mix-028 | mix | 0.4000 | 这段音频的 quality 还需要人工再听一遍。 | 这段音频的夸了几还需要人工再 |
| tts-proper-028 | proper | 0.4000 | 薄荷味的薄饼烙得格外薄，一卷就破。 | 不合胃的薄饼烙的格外包一卷就 |
| tts-mix-017 | mix | 0.3889 | 写批处理脚本的时候，别忘了把 input 格式统一。 | 血批除离脚本的时候别忘了把音菩萨统 |

### ltvox-02 最差 5 条对照

| id | 子集 | CER | 参考文本 | ASR 转写 |
|---|---|---|---|---|
| tts-mix-017 | mix | 0.4444 | 写批处理脚本的时候，别忘了把 input 格式统一。 | 血批除了一脚本的时候别忘了吧 IN PUT格式统 |
| tts-base-001 | base | 0.3750 | 水开了，先倒一杯吧。 | 水开了先到一 |
| tts-mix-005 | mix | 0.3571 | 这条 pipeline 的第三步总是出现 audio 故障。 | 这条 HIGHFLY的第三部总是出现阿迪哦故障 |
| tts-mix-011 | mix | 0.3125 | 这个 app 打开首页要等好几秒，体验不好。 | 这个哎打开手液要等好几秒体验 |
| tts-proper-012 | proper | 0.3125 | 饭盛好了，盛汤的碗在灶台左边放着呢。 | 范县好了盛汤的晚在灶台左边放 |

### ltvox-03 最差 5 条对照

| id | 子集 | CER | 参考文本 | ASR 转写 |
|---|---|---|---|---|
| tts-mix-028 | mix | 0.6667 | 这段音频的 quality 还需要人工再听一遍。 | 这段音频的夸 |
| tts-mix-018 | mix | 0.4000 | 生成 output 之前要先做一遍完整性检查。 | 深沉奥特之前要先做一遍完整性 |
| tts-proper-024 | proper | 0.4000 | 西藏的布达拉宫值得一生去看一次。 | 洗澡的布达拉公职的医生去看一次 |
| tts-base-001 | base | 0.3750 | 水开了，先倒一杯吧。 | 谁开的先到一杯吧 |
| tts-mix-005 | mix | 0.3571 | 这条 pipeline 的第三步总是出现 audio 故障。 | 这条拍的第三部总是出现奥迪哦 |

### melotts 最差 5 条对照

| id | 子集 | CER | 参考文本 | ASR 转写 |
|---|---|---|---|---|
| tts-mix-024 | mix | 0.7500 | 播放链路上 playback 的缓存水位要盯紧一点。 | 我方联路上推 B的缓存是围绕顶级 |
| tts-proper-012 | proper | 0.6875 | 饭盛好了，盛汤的碗在灶台左边放着呢。 | 发生好了让他弄完再造凯左边放 |
| tts-proper-024 | proper | 0.6000 | 西藏的布达拉宫值得一生去看一次。 | 一张都不打拉公职的医生去看一次 |
| tts-proper-028 | proper | 0.6000 | 薄荷味的薄饼烙得格外薄，一卷就破。 | 不合胃的保比闹得格外包一卷酒铺 |
| tts-num-030 | num | 0.5882 | 球队本赛季赢了二十三场，输九场，平两场。 | 本赛季到二十三场数据又唱你俩 |

## 响度归一与盲听包

- 归一目标：RMS **−20 dBFS**、峰值 **≤ −1 dBFS**；脚本 `scripts/acceptance/tts-eval-loudnorm-blindpack.py`（SHA-256 `8c98b0f7a6b664f2ca91153140c1da1d7ab2dc4f5515726ab9be3aa43a8d49b9`），策略见清单 notes。
- 限幅记录：ltvox-01: soft-limit 1/40、低增益重归一 0，ltvox-02: soft-limit 0/40、低增益重归一 0，ltvox-03: soft-limit 0/40、低增益重归一 0，melotts: soft-limit 0/40、低增益重归一 0。
- 盲包：基准文本 40 条（每子集 10／10／10／10）× 4 候选 = **160** 条样本，随机盲序编码，位于持久盘 `<EVAL_ROOT>/blind/pack/`（不入库）；映射表 `<EVAL_ROOT>/blind/mapping.json`（SHA-256 `9f95b33362963b67…`，评分结束后揭示）；答题表模板 `evidence/tts/blind-answer-sheet.md`。
- 采样率保留各候选原生值（LtVox 16 kHz、MeloTTS 44.1 kHz，docs/21 选项 A）；归一后 WAV 不用于 CER。
- 非纯线性增益样本：ltvox-01 1，ltvox-02 0，ltvox-03 0，melotts 0。

## 盲听 MOS（#67 已回收）

- 本节当时为 NOT RUN（本包仅提供盲听素材、答题表与统计口径；**AI 不编造人工评分**）。#67/P5-V12 已回收负责人本人盲听 160 条：MOS ltvox-01 3.55 / ltvox-02 3.77 / ltvox-03 4.40 / melotts 3.90，全部数字、≤2 清单与根因起草见 [blind-mos-summary.md](blind-mos-summary.md) 与定稿 [P5-V12-QUALITY-REPORT.md](P5-V12-QUALITY-REPORT.md) §表5（`EV-TTS-008`）。

## OQ-12 TTS 侧（#67 已收口）

- 本节当时为 NOT RUN（本切片不预写选型结论）。#67/P5-V12 已按负责人裁决收口：**主推荐声线 ltvox-03（style=1）、MeloTTS 定位 P10 备用切换候选**（DEC-P5-010），定稿见 [P5-V12-QUALITY-REPORT.md](P5-V12-QUALITY-REPORT.md) §表7 与 docs/13 OQ-12 行。
- 已披露限制：`rate` 仅支持 1.0（DEC-P5-001 / REQ-TTS-001 语速偏差）；LtVox 声线固定 3 个。

## 复现方式

```bash
# 0) 目标机构建（LtVox 自检二进制 + P4 ASR 链）
LTVOX_UPSTREAM_DIR=<pinned checkout> npm run test:ltvox:target   # 构建+契约
cmake -S native -B build/native-sherpa -G Ninja -DDIIS_BUILD_MODEL_SERVICES=ON -DDIIS_BUILD_SHERPA_ASR=ON && cmake --build build/native-sherpa
# 1) 语料校验/再生（字节级）
npm run eval:tts:corpus
# 2) 跑批（串行；产物 WAV 只落持久盘 <EVAL_ROOT>，不入库）
npm run eval:tts:ltvox
npm run eval:tts:ltvox -- --style 0   # P2-11 全量 style 扫描（2/3 同理；独立泳道）
npm run eval:tts:svc-matrix           # P2-11 服务出口 16k/24k/48k 参数矩阵（需 LTVOX_MODEL_DIR 或上游 checkout 于 XDG 缓存目录）
npm run eval:tts:melotts:fetch   # 已批准下载：URL+SHA-256+MIT 校验
npm run eval:tts:melotts
# 3) 参考 CER（P4 已验收 ASR 链）与盲听包
npm run eval:tts:cer
npm run eval:tts:blindpack
# 4) 汇总报告与仓库内证据校验
npm run eval:tts:report
npm run eval:tts:verify
```

- 证据文件（本报告引用，全部入库且不含音频/家目录字面量）：`evidence/tts/corpus/`、`evidence/tts/raw/*.json`、`evidence/tts/blind-answer-sheet.md`。
- 音频与权重：一律留持久盘且不入库（docs/21 §不入库与授权边界；`.gitignore` 已覆盖 *.wav/*.pcm）。
