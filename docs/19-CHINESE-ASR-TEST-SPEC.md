# 中文 ASR 测试规范

> 文档版本 0.5.1 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [测试集构成](#测试集构成) · [清单格式](#清单格式) · [音频预处理](#音频预处理) · [文本归一化](#文本归一化) · [指标定义](#指标定义) · [脚本实现映射](#脚本实现映射) · [报告口径](#报告口径) · [测试到证据的映射](#测试到证据的映射) · [不入库与授权边界](#不入库与授权边界)

## 范围

本文冻结 P4 中文 ASR 的测试集来源、归一化规则与指标定义。**未按本文口径测得的数字不得写入 ASR 报告**，否则不同轮次结果不可比。设计与进程边界见 [docs/18](18-ASR-PROVIDER-DESIGN.md)，裁决见 [ADR-019](../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md)。P4-V5（#49）已把本文的归一化与指标定义逐项对齐到 `scripts/acceptance/` 的脚本实现（见「脚本实现映射」）；引擎语义（sherpa endpoint 真机断句行为）与 E4 数字已由 P4-V7/V9/V10 产出、P4-V11（#53）完成最终对齐（`TEST-ASR-001..009` 全 PASS，CER/首字延迟/RTF 数字见 [EV-ASR-011](../evidence/asr/EV-ASR-011.md) 与 `EV-ASR-016..020`）。

## 测试集构成

| 子集 | 条数 | 来源 | 说话人 | 标注 | 测什么 |
|---|---|---|---|---|---|
| `zh-base` | 200 | 本机 Common Voice zh-CN clean 池筛选（CC0） | ≥10（实际按 CV 元数据记录） | `human` | 通用中文 CER、partial、首字延迟 |
| `zh-num` | 50 | LtVox 合成（固定 50 句数字/数量表达脚本） | 3 个本机音色 | `synthetic` | 数字与量词识别 |
| `zh-mix` | 50 | LtVox 合成（固定 50 句中英混读脚本） | 3 个本机音色 | `synthetic` | 中英混读切分与英文 token |
| `zh-proper` | 50 | Genshin 中文语料真人专有名词（本地评测） | 按语料元数据 | `human` | 专有名词识别 |

- 每个子集单独出 CER，**禁止合并成单一头条 CER**。
- `zh-num`/`zh-mix` 为合成语音，其 CER 与真人 CER 分表报告（RK-11 缓解措施）；合成结果不得用于宣称真人场景准确率。
- 抽选规则须可复现：清单记录筛选条件与随机种子，条数不足时如实登记缺口而非凑数。

## 清单格式

清单为 JSON，随仓库入库（仅清单，不含音频）：

```json
{
  "subset": "zh-base",
  "source": "common_voice_zh_cn",
  "license": "CC0-1.0",
  "label": "human",
  "created": "2026-12-25",
  "selection": { "pool": "clean", "seed": 20261225, "criteria": "duration 2-8s; no placeholder" },
  "items": [
    { "id": "zh-base-001", "audio_ref": "cv:common_voice_zh-CN_12345678.mp3",
      "speaker_id": "cv-spk-001", "text": "今天天气不错", "duration_ms": 2400 }
  ]
}
```

- `audio_ref` 为逻辑引用（CV 文件名、合成脚本 id、Genshin 相对路径），**不得**指向仓库内音频文件。
- 音频在目标机按 `audio_ref` 解析到本地路径，解析失败即该条记为 `BLOCKED` 并在报告中列明。

## 音频预处理

1. 统一转 16 kHz / 单声道 / S16LE（`ffmpeg -ar 16000 -ac 1 -sample_fmt s16`）。
2. 去除首尾静音（能量门限相对峰值 −40 dB，最短保留 200 ms），记录原始与处理后时长。
3. 每帧 10 ms（160 采样）喂入，帧间不插入人为延迟；实时喂入用于延迟测量，加速喂入只用于 CER 测量且须标注 `rtf_mode=offline`。

## 文本归一化

参考文本与识别文本**应用同一套归一化**后才计分：

1. 去除所有标点与空白（中英文标点、全角空格一并去除）。
2. 英文统一小写。
3. 汉字数字与阿拉伯数字互转后比较：`zh-num` 子集把参考文本中的阿拉伯数字转为汉字读法（如 `3` → `三`、`12` → `十二`），识别结果同样转汉字后比较；报告须注明该转换规则。
4. 不删除语气词、不合并同音字、不做拼音近似匹配（同音不同字一律算错）。
5. 归一化脚本随仓库入库（`scripts/acceptance/asr_normalize.py`），数字转写通过 `digits="hanzi"`（CLI `--digits hanzi`）启用；报告附 `normalizer_sha256`。

## 指标定义

| 指标 | 定义 | 用于 |
|---|---|---|
| CER | 字符级编辑距离 `(S+D+I)/N`，中文按字、英文按词（空格切分后小写）；`N` 为参考单位总数 | `TEST-ASR-002` 及各子集准确率 |
| 首字延迟 | 从该 utterance 第一个非静音帧的时间戳到首个**非空** `partial` 事件的时间差，毫秒；报告 p50/p95 | `TEST-ASR-001`、`TEST-ASR-003` |
| 首 partial 时刻 | 首个非空 `partial` 相对音频结束时刻的位置；要求早于音频结束 | `TEST-ASR-003` |
| 首字不劣化（`TEST-ASR-004` 通过条件） | 同一批 clip 各跑「有 prime」与「无 prime」两遍：两遍 `final` 归一化文本逐条相同、partial 事件数逐条相同、且首字一致条数差值 delta = 有 prime 一致数 − 无 prime 一致数 ≥ 0（`replay_pre_roll()` 未丢首字帧）。**这是 `TEST-ASR-004` 的通过条件**（DEC-P4-015 修订，2026-12-25 批准） | `TEST-ASR-004` |
| 模型首字准确率（观察项，不设通过线） | `final` 归一化文本首字符与参考文本首字符一致的条数 / 总数，有 prime 与无 prime 各报一次。它是模型识别准确率，不是 prime 机制可靠性，**不设 ≥95% 或任何 PASS 阈值** | 报告披露 |
| RTF | 引擎解码 CPU 时间 / 音频时长；报告均值与 p95 | 资源与选型对比 |
| final 唯一性 | 正常断句（endpoint）与兜底（`finalize`）双轨下，每个 utterance 的终态事件（`final` + `error`）合计必须为 1；正常完成时 `final` 计数为 1、`error` 计数为 0 | `TEST-ASR-002` |
| 串扰 | 事件 `utterance_id` 与当前 claim 不一致的条数，必须为 0 | `TEST-ASR-005` |

## 脚本实现映射

每个口径都有对应脚本，报告中的数字必须能追溯到下列函数：

| 口径 | 脚本与入口 |
|---|---|
| 去标点/空白、小写 | `scripts/acceptance/asr_normalize.py` → `normalize(text, digits="keep")` |
| 阿拉伯数字→汉字读法 | `scripts/acceptance/asr_normalize.py` → `normalize(text, digits="hanzi")` / `int_to_hanzi(n)` |
| CER（含 S/D/I 分解） | `scripts/acceptance/asr_metrics.py` → `units()`、`cer()`；CLI `cer --ref --hyp [--digits hanzi]` |
| 首字延迟 | `scripts/acceptance/asr_metrics.py` → `first_partial_latency_ms()`（单条）+ `summarize()`（p50/p95） |
| 首 partial 时刻 | `scripts/acceptance/asr_metrics.py` → `first_partial_position_ms()` |
| 首字不劣化（`TEST-ASR-004`） | `scripts/acceptance/asr_metrics.py` → `first_char_no_regression()` |
| 模型首字准确率（观察项） | `scripts/acceptance/asr_metrics.py` → `first_char_retention()` |
| RTF | `scripts/acceptance/asr_metrics.py` → `rtf(cpu_seconds, audio_seconds)`（单条）+ `summarize()`（均值/p95） |
| final 唯一性 | `scripts/acceptance/asr_metrics.py` → `final_uniqueness()` |
| 串扰 | `scripts/acceptance/asr_metrics.py` → `crosstalk(events, claimed)` |
| 一次汇总 | `scripts/acceptance/asr_metrics.py report --events --refs [--digits hanzi]`，输出内嵌 `normalizer_sha256` 与 `digits` |

`asr_e4_run.sh` 只调用上述脚本，不内联另一套度量逻辑；`tests/python/test_asr_metrics.py` 覆盖归一化与各指标函数的边界（空参考、空 partial、错误 utterance、空样本与分位插值）。

## 报告口径

ASR 报告须包含以下表格，缺一不可：

1. **准确率总表**：按子集分行，列出条数、CER、标注（`human`/`synthetic`）、来源与许可证；真人表与合成表分开。
2. **延迟表**：首字延迟 p50/p95、首 partial 相对音频结束位置、RTF。
3. **稳定性表**：`final` 唯一性、`error` 数、串扰数、`finalize` 超时数、`rejected_stale_frames`。
4. **对比表**：主候选（sherpa 流式 Zipformer `bilingual-zh-en-int8`）与第二候选（Paraformer-zh int8）同集 CER（P4-V10 #52 实测：`EV-ASR-011` 总表 vs [EV-ASR-020](../evidence/asr/EV-ASR-020.md)，同清单/同参考/同归一化/同计分）；第二候选为非流式，流式指标列填 `N/A (non-streaming)`，离线诊断 RTF 不得当作流式 RTF，两者不可直接横比。
5. **未测项与缺口**：如未下载 14M 基线权重，明确写「未复现 kit ADR-0002 的 13.57%/32.11% 基线，原因：未下载该权重（用户裁决）」。

禁止事项：合并真人与合成结果、用 `rtf_mode=offline` 的数字冒充实时延迟、把 E3 结果标为 E4、对较差子集隐去数字、用非流式候选的 CER 优势冒充流式主链路更优。V10 对比表的可比范围只有 CER：非流式候选没有 partial/endpoint/finalize 语义，流式指标列一律 `N/A (non-streaming)`。

## 测试到证据的映射

| 测试 | 环境 | 度量方法 | 证据 |
|---|---|---|---|
| TEST-ASR-001 | 目标机（E4） | 长句流式输入，统计每句 partial 数与首字延迟 | `evidence/asr/EV-ASR-011.md`（V9 已填写） |
| TEST-ASR-002 | 目标机（E4） | 输入后静音，校验 final=1 并计 CER | `evidence/asr/EV-ASR-012.md`（V9 已填写） |
| TEST-ASR-003 | 目标机（E4） | 10 ms 帧实时喂入长音频，首 partial 早于音频结束 | `evidence/asr/EV-ASR-013.md`（V9 已填写） |
| TEST-ASR-004 | 目标机（E4） | prime / 无 prime 对照，首字不劣化（两遍 final/partial 一致、delta ≥ 0）；模型首字准确率单报不设线 | `evidence/asr/EV-ASR-014.md`（V9 已填写） |
| TEST-ASR-005 | CI（E3） | 两 utterance 依次 claim，串扰=0 | `evidence/asr/EV-ASR-005.md` |
| TEST-ASR-006 | CI（E3） | 注入引擎无响应，finalize 3 s±0.5 s 返回 `error` | `evidence/asr/EV-ASR-006.md` |
| TEST-ASR-007 | CI（E3） | release 后继续 push，后续事件=0 | `evidence/asr/EV-ASR-007.md` |
| TEST-ASR-008 | CI（E3） | reset 后新 utterance，残留文本=0 | `evidence/asr/EV-ASR-008.md` |
| TEST-ASR-009 | 目标机（E4） | utterance 边界切换两个实现，丢失=0、重复=0 | `evidence/asr/EV-ASR-015.md`（V9 已填写） |

证据编号口径（P4-V7 修正，DEC-P4-012）：`EV-ASR-001`（V1 E3）、`EV-ASR-002`（V6 自检）、`EV-ASR-005..008`（V2/V3 E3）已被占用，不再指向本表对应 E4 TEST；原留给 V9 的 `EV-ASR-003/004` 及与 `005/006` 冲突的旧四子集区间 `EV-ASR-003..006` 废止，V9 四子集分次原始运行改用 `--evidence-id EV-ASR-016..019`（`zh-base`/`zh-num`/`zh-mix`/`zh-proper`），汇总证据写 `EV-ASR-011..015.md`（不存在的文件在 V9 执行前不建空壳）。`final` 双轨口径下「final 唯一性」指该 utterance 终态事件总数（endpoint 自发 `final` + `finalize` 兜底产生的 `final`/`error` 合计）恰为 1。`EV-ASR-010` 是 V7 切片自测（E4），不对应任何正式 TEST ID。P4-V10（#52）的第二候选同集对比记录在 `EV-ASR-020`，不是 TEST ID 证据、不改变 `TEST-ASR-001/002/003/004/009` 的既有判定。`TEST-ASR-004` 的口径已按 DEC-P4-015（2026-12-25 批准）修订为「首字不劣化」，按修订口径本轮判 PASS，原字面口径（首字一致率 ≥95%）实测 0.600 的 FAIL 事实与根因在 [EV-ASR-014](../evidence/asr/EV-ASR-014.md) 保留留痕。

CI 侧只用合成夹具（`tests/fixtures/`）验证协议与状态机，**不得**用于产生 CER 数字。

## 不入库与授权边界

- 音频、切片、特征与衍生权重一律不入 git（`.gitignore` 已含 `*.wav`/`*.pcm`）；仓库只收清单、脚本与 JSON 指标。
- `zh-proper` 使用 Genshin 语料：仅本机非商业研究评测，不上传云端、不公开分发（RK-19）。
- 合成语料由本机 LtVox 生成，不引入第三方授权风险，但须显式标注 `synthetic`。
- 许可证（CV CC0、Zipformer/LtVox 权重非商业限制）在报告中逐项标注（RK-04）。
