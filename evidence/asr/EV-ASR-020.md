# EV-ASR-020 P4-V10 第二候选同集对比：Paraformer-zh int8 非流式与 OQ-12 选型数据

> 文档版本 0.1.2 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [候选与许可证](#候选与许可证) · [口径与命令](#口径与命令) · [CER 对比表](#cer-对比表) · [流式指标不可比项](#流式指标不可比项) · [计分口径交互诊断](#计分口径交互诊断) · [诚实性与边界](#诚实性与边界) · [OQ-12 结论](#oq-12-结论)

## 范围

P4-V10（[#52](https://github.com/Oshibuki/DIIS-audio-agent/issues/52)）目标机证据，等级 **E4**（本机即目标设备 Ryzen 7 7840HS，本地持久盘权重）。用同一批四子集清单（[corpus/](corpus/README.md)）、同一参考文本、同一归一化脚本 `asr_normalize.py`（SHA-256 `4a7e4abbb2dc3fd2efde369e400f745d165fdec2c798f92073428347523e0dc1`）与同一 `asr_metrics.py` 计分，对第二候选 **Paraformer-zh int8（非流式）** 与主候选 **sherpa-onnx 流式 Zipformer `bilingual-zh-en-int8`**（[EV-ASR-011](EV-ASR-011.md)，`EV-ASR-011-summary.json`）做同集 CER 对照，为 [OQ-12](../../docs/13-EVIDENCE-LEDGER-AND-OPEN-QUESTIONS.md) 提供可裁决的数据。

本文不是 `docs/11` 的 TEST ID 证据（V10 无对应 TEST），不改变 `TEST-ASR-001/002/003/004/009` 的既有判定。`TEST-ASR-004` 已按 DEC-P4-015 修订口径（2026-12-25 项目负责人批准）判 PASS（[EV-ASR-014](EV-ASR-014.md)）；本文更不改变该判定。

## 候选与许可证

| 项 | 内容 |
|---|---|
| 候选名 | Paraformer-zh int8（FunASR Paraformer，非自回归 / 非流式） |
| 本机权重 | 持久盘 `~/.local/share/ai-models/library/asr/funasr-paraformer-zh/int8/`（`model.int8.onnx` 243,371,218 B，`tokens.txt` 8,404 行；不写死用户名路径，ADR-016） |
| SHA-256 | `model.int8.onnx` = `f36a0433bcf096bd6d6f11b80a3ac8bed110bdca632fe0d731df8d1a84475945`；`tokens.txt` = `59aba8873a2ed1e122c25fee421e25f283b63290efbde85c1f01a853d83cb6e6` |
| 上游对应 | ModelScope `iic/speech_paraformer-large_asr_nat-zh-cn-16k-common-vocab8404-pytorch` 系列（词表 8,404 条与 `vocab8404` 一致；本地导出包未留上游 commit，如实标注） |
| 权重许可证 | **Apache License 2.0**（ModelScope 模型 API 的 `License` 字段，2026-12-25 API 查询返回；记录见 DEC-P4-016） |
| 推理栈 | sherpa-onnx 1.13.8 offline recognizer + ORT 1.28.2（与主候选同一预编译库与同一 ORT，`DT_RPATH` 单一 ABI，`env -u LD_LIBRARY_PATH`） |
| 运行器 | `native/services/asr/cli/asr_offline.cpp` → `diis-asr-offline`（独立二进制，不改 V7 冻结的流式服务契约、不改 `src/asr/`、不改 `schemas/`） |
| 线程 | `--num-threads 2` |
| 流式能力 | 无 partial / 无 endpoint（非流式整段转写；按 [docs/17](../../docs/17-COMPATIBILITY-POLICY.md) 不得包装为伪流式） |
| 项目边界 | 本机非商业研究范围（ADR-010；全项目受 LtVox/AISHELL-3 与 Genshin 授权边界约束） |

主候选许可证对照：`bilingual-zh-en-int8` 流式 Zipformer 权重（sherpa-onnx 上游 Apache-2.0 代码 + 本机持久盘已记录 SHA-256；权重许可沿用 ADR-010 非商业研究边界，详见 [EV-ASR-011](EV-ASR-011.md) 与 RK-04 既有记录）。

## 口径与命令

- 四个子集独立计 CER，**真人（`zh-base`/`zh-proper`）与合成（`zh-num`/`zh-mix`）分表**，不合并头条 CER；`zh-num` 用 `digits="hanzi"`，其余 `digits="keep"`（与 V9 完全一致）。
- 参考文本固定来自 `evidence/asr/corpus/{zh-base,zh-num,zh-mix,zh-proper}.json`，与主候选同一份参考，不重标、不删难条。
- 非流式仅跑离线整段转写：`audio_ms` 由 WAV 采样数换算，`decode_ms` 为单条 `SherpaOnnxDecodeOfflineStream` 墙钟；`rtf_offline_diagnostic = decode_ms 合计 / 音频时长` 仅作离线诊断，**不是**流式 RTF。
- 复现命令：

```bash
cmake -S native -B build/native-sherpa -G Ninja \
  -DDIIS_BUILD_MODEL_SERVICES=ON -DDIIS_BUILD_SHERPA_ASR=ON
cmake --build build/native-sherpa --target diis-asr-offline
.venv/bin/python scripts/acceptance/asr_paraformer_compare.py \
  --model ~/.local/share/ai-models/library/asr/funasr-paraformer-zh/int8 \
  --out evidence/asr/raw/EV-ASR-020-summary.json
```

- 机器可读汇总：[EV-ASR-020-summary.json](raw/EV-ASR-020-summary.json)；逐条假设文本（只有 ref/hyp/CER，无音频）：`raw/EV-ASR-020-{zh-base,zh-num,zh-mix,zh-proper}-clips.json`（均入 git；音频与逐帧大文件不入 git）。

## CER 对比表

**真人（human）**

| 子集 | 条数 | Paraformer-zh int8（非流式）CER (S/D/I/N) | 主候选（流式 Zipformer）CER | delta（第二−主） | 精确匹配条数 | 单条 CER p50 / p95 |
|---|---|---|---|---|---|---|
| `zh-base` | 200 | **0.10056** (252/2/13/2655) | 0.21017 | **−0.10961** | 95/200 | 0.0476 / 0.5842 |
| `zh-proper` | 50 | **0.04567** (53/2/3/1270) | 0.33937 | **−0.29370** | 20/50 | 0.0267 / 0.1366 |

**合成（synthetic）**

| 子集 | 条数 | Paraformer-zh int8（非流式）CER (S/D/I/N) | 主候选（流式 Zipformer）CER | delta（第二−主） | 精确匹配条数 | 单条 CER p50 / p95 |
|---|---|---|---|---|---|---|
| `zh-num` | 50 | **0.04655** (16/1/8/537) | 0.13035 | **−0.08380** | 41/50 | 0.0000 / 0.3325 |
| `zh-mix` | 50 | **0.21298** (44/1/60/493) | 0.33671 | **−0.12373** | 31/50 | 0.1742 / 0.9500 |

- 350/350 条全部解码成功（`blocked=0`），无空输出；主候选的 4 条 `zh-base` 低能量/长静音异常音频在非流式整段转写下反而产出文本（`zh-base-012` CER 0.21053、`044` 0.625、`085` 0.0、`131` 0.0），说明其空输出是流式喂入口径与起始静音共同作用，**不**代表主候选权重更差；该事实如实披露、不改 V9 已冻结的 350 条全量 CER。
- 较差子集如实保留：`zh-mix` 0.21298 仍是四子集最高（英文单词被逐字母输出成单字符 token，见下节诊断）；`zh-num` 的 0.04655 含归一化对小数/百分号/前导零的处理交互（见下节），不粉饰。
- 离线诊断 RTF（`decode_ms/audio_ms`，2 线程，非流式，**不可**当作流式 RTF）：`zh-base` 0.02819（30.178 s / 1070.603 s）、`zh-num` 0.03353（3.967 s / 118.309 s）、`zh-mix` 0.02991（4.910 s / 164.138 s）、`zh-proper` 0.02888（8.946 s / 309.748 s）。该值来自逐条 `decode_ms` 墙钟合计，重跑会小幅波动，以 `EV-ASR-020-summary.json` 为准；CER 与结论不受墙钟波动影响。

## 流式指标不可比项

Paraformer-zh int8 是**非流式**整段转写模型，没有 partial、endpoint、finalize 与逐帧喂入语义。按 [docs/19](../../docs/19-CHINESE-ASR-TEST-SPEC.md)「报告口径」第 4 条，以下列一律标 `N/A (non-streaming)`，**不得与主候选横比**：

| 指标 | Paraformer-zh int8 | 主候选（V9 实测，见 EV-ASR-011/012/013） |
|---|---|---|
| 首字延迟 p50 / p95 | N/A (non-streaming) | 离线口径 16–48 ms / 26.6–69 ms；realtime 长句 p50 1694 ms / p95 2013.65 ms |
| 首 partial 相对音频结束位置 | N/A (non-streaming) | 四子集 p50 −43.5 ～ −102 ms（均早于音频结束） |
| 每句 partial 覆盖 | N/A (non-streaming) | 离线 346/350；realtime 长句 10/10 |
| 终态唯一性 / `final` 唯一 | N/A (non-streaming) | 350/350 终态唯一=1，final=1、error=0、超时=0、串扰=0 |
| 流式 RTF（CPU s / 音频 s） | N/A (non-streaming)（仅有离线诊断值，见上节） | 0.08681–0.11825（`rtf_mode=offline`，2 线程） |

**可比范围只有 CER**（同清单、同参考、同归一化、同计分函数）。任何「Paraformer CER 更低所以整条链路更好」的说法都不成立：非流式模型按 [docs/17](../../docs/17-COMPATIBILITY-POLICY.md) 必须如实声明 `streaming: "no"`，不得包装成伪流式 partial 去满足 `TEST-ASR-001/003`。

## 计分口径交互诊断

以下两项是**诊断观察**，不替代冻结口径数字；已记入 DEC-P4-017，P4-V11（#53）复核维持为诊断观察、不更改冻结口径下发布的数字，是否修订归一化规则须由项目负责人另行决定：

1. **`zh-num` 的 `digits="hanzi"` 对非整数/前导零表达不等价**：当前 `asr_normalize.py` 把 `2.5`→`二十五`、`17.5%`→`一百七十五`、`42%`→`四十二`、`001`→`一`、`050`→`五十`、`CA1832`→`ca一千八百三十二`，而识别结果是自然读法（`二点五`、`百分之十七点五`、`百分之四十二`、`零零一`…）。受影响 5 条（`zh-num-014/032/038/047/049`，ref 单位合计 N=56）CER 0.375；其余 45 条 CER 仅 0.00832。这是**度量规则**的产物，不是模型数字能力差；冻结口径下按全量 0.04655 如实报告，未按子集剔除。
2. **`zh-mix` 的逐字母英文输出按词计分产生 insertions**：6 条（`zh-mix-011/018/029/034/035/039`）识别为 `j s o n`、`t i m e s t a m p` 形式，归一化去空白后 `units()` 仍按空格切词，`json` 被计为 4 个单字符 token（参考为 1 个词）。把单字母序列折叠后再计分（仅诊断）为 0.12576。主候选 `zh-mix` 0.33671 仅有 1 条（`zh-mix-008`）出现逐字母输出，其误差主要是英文词整体错识与插入（`zh-mix-039` 仅出 `请把 MAKED`），**两候选的 `zh-mix` 误差结构不同**，该诊断只解释第二候选的偏高部分，不改双方已冻结的数字。

## 诚实性与边界

- 本文全部数字为 E4 目标机真实权重与真实语料实测，非 E3 Mock、非外部历史数据；音频未入 git、未上云。
- 非流式与流式的流式指标不可横比；离线诊断 RTF 不冒充流式 RTF 或实时延迟。
- `zh-num`/`zh-mix` 为 LtVox 合成语音（RK-11），其 CER 不用于宣称真人场景准确率；真人表与合成表分开。
- `zh-proper` 使用已授权 Genshin 7.0 CN 真人语料，仅本机非商业研究评测（RK-19），假设文本只入 git 假设文件、音频不入 git。
- 许可证：Paraformer 权重 Apache-2.0（ModelScope 模型 API，DEC-P4-016），但项目整体仍受 ADR-010 非商业研究边界约束；不因引入 Apache-2.0 权重放宽该边界。

## OQ-12 结论

**可裁决结论（ASR 部分）**：

1. **流式主链路维持主候选** sherpa-onnx streaming Zipformer `bilingual-zh-en-int8`：四子集 CER 更高（0.13035–0.33937），但它是本机唯一满足 `streaming` + `partial_results` 能力契约、经 E4 验证 `TEST-ASR-001/002/003/009` PASS 的候选；流式能力是 `docs/17` 的硬门槛，CER 不能换取该能力。
2. **Paraformer-zh int8 记为「离线/整段转写可选候选」**：四子集 CER 全面低于主候选（真人 `zh-base` 0.10056 / `zh-proper` 0.04567；合成 `zh-num` 0.04655 / `zh-mix` 0.21298；delta −0.084 ～ −0.294），但无 partial/endpoint，只可作为如实声明 `streaming: "no"` 的离线整段后端，**不得**作为流式主链路默认。
3. **是否需要「流式主链路 + 离线精转」双后端**：本阶段不动工（会改 Provider 契约与 `docs/17` 能力匹配），留 P5/P6 交互体验设计（例如最终稿精度与延迟权衡）再评估；若届时决定要流式高精度，需按外部资源授权表报批下载 streaming Paraformer（本机未装，未下载，见 RK-14 同类约束），不在 P4 结论内。
4. **OQ-12 整体仍保持 Open 至 P5**：OQ-12 含 TTS 选型，TTS 双实现/第二候选同集对比按既有裁决留 P5（`TEST-TTS-007` 与 TTS 第二候选）。ASR 选型的可裁决数据已在本文件与 [EV-ASR-011](EV-ASR-011.md) 落定，P5 只需补 TTS 侧。

**未做/缺口**：未复现 kit ADR-0002 的 13.57% / 32.11% 外部基线（14M 权重未下载，DEC-P4-004）；未测 SenseVoice int8/Parakeet 0.6B 等其他本机非流式候选（DEC-P4-005 只选 Paraformer-zh int8 作第二候选，以控制工作量与同栈一致性）。
