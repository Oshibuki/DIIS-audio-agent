# EV-ASR-011 P4-V9 目标机 E4 实测：TEST-ASR-001 Partial 与四子集指标总表

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境与命令](#环境与命令) · [准确率总表](#准确率总表) · [延迟表](#延迟表) · [稳定性表](#稳定性表) · [未测项与缺口](#未测项与缺口) · [诚实性与边界](#诚实性与边界) · [结论](#结论)

## 范围

P4-V9（[#51](https://github.com/Oshibuki/DIIS-audio-agent/issues/51)）目标机 E4 证据，等级 **E4**（本机即目标设备 Ryzen 7 7840HS；sherpa-onnx 1.13.8 预编译库 + ORT 1.28.2 + 本地持久盘 `bilingual-zh-en-int8` 流式权重）。本文对应 `docs/19` 的 `TEST-ASR-001`（Partial）并给出四子集完整指标总表；`TEST-ASR-002/003/004/009` 分别见 [EV-ASR-012](EV-ASR-012.md)、[EV-ASR-013](EV-ASR-013.md)、[EV-ASR-014](EV-ASR-014.md)、[EV-ASR-015](EV-ASR-015.md)；四子集分次原始运行见 `EV-ASR-016..019.md`。归一化脚本 `asr_normalize.py` SHA-256 `4a7e4abbb2dc3fd2efde369e400f745d165fdec2c798f92073428347523e0dc1`，所有数字由 `scripts/acceptance/asr_metrics.py` 与其同集函数计算，未内联第二套度量逻辑。

## 环境与命令

- 目标机：Deepin 25，x86_64，Ryzen 7 7840HS，2 推理线程（`--num-threads 2`）；`env -u LD_LIBRARY_PATH` 保证单一 sherpa/ORT ABI（DT_RPATH，见 [EV-ASR-010](EV-ASR-010.md)）。
- 四子集清单与音频：`evidence/asr/corpus/`（仅清单入 git，音频落盘 `~/chotu_eval/diis_asr_corpus/` 与 `~/chotu_eval/clean/audio/`）。
- 复现命令（复用 V7 的 `asr_e4_run.sh`）：

```bash
export MODEL_DIR=<持久盘>/bilingual-zh-en-int8
for spec in "zh-base:EV-ASR-016:keep" "zh-num:EV-ASR-017:hanzi" \
            "zh-mix:EV-ASR-018:keep" "zh-proper:EV-ASR-019:keep"; do
  IFS=: read -r s e d <<< "$spec"
  ./scripts/acceptance/asr_e4_run.sh --manifest "evidence/asr/corpus/$s.json" \
    --evidence-id "$e" --model-dir "$MODEL_DIR" \
    --wav-root ~/chotu_eval/diis_asr_corpus --cv-audio-dir ~/chotu_eval/clean/audio \
    --digits "$d" --yes
done
.venv/bin/python scripts/acceptance/asr_e4_report.py \
  --run zh-base=EV-ASR-016=keep --run zh-num=EV-ASR-017=hanzi \
  --run zh-mix=EV-ASR-018=keep --run zh-proper=EV-ASR-019=keep \
  --out evidence/asr/raw/EV-ASR-011-summary.json
```

- 机器可读汇总：[EV-ASR-011-summary.json](raw/EV-ASR-011-summary.json)；每子集 raw `[EVID]`-metrics.json / -cpu.json / .stdout.txt 入 git，逐帧 `*-events.jsonl` 不入 git（`.gitignore`）。

## 准确率总表

真人与合成分表；每个子集单独出 CER，禁止合并为单一头条 CER（`docs/19`）。离线加速喂入（`rtf_mode=offline`）。

**真人（human）**

| 子集 | 条数 | CER (S/D/I/N) | 来源 | 许可证 | digits |
|---|---|---|---|---|---|
| `zh-base` | 200 | **0.21017** (453/100/5/2655) | Common Voice zh-CN clean 池 | CC0-1.0 | keep |
| `zh-proper` | 50 | **0.33937** (89/338/4/1270) | 已授权 Genshin 7.0 CN 真人专有名词 | 本机非商业研究（RK-19） | keep |

**合成（synthetic）**

| 子集 | 条数 | CER (S/D/I/N) | 来源 | 许可证 | digits |
|---|---|---|---|---|---|
| `zh-num` | 50 | **0.13035** (31/33/6/537) | LtVox 上游 `chain_host` 811d669 | Apache-2.0（权重限非商业研究） | hanzi |
| `zh-mix` | 50 | **0.33671** (86/54/26/493) | LtVox 上游 `chain_host` 811d669 | Apache-2.0（权重限非商业研究） | keep |

较差子集数字如实保留：`zh-proper` 33.94%（专有名词与长句，D=338 为主要误差）、`zh-mix` 33.67%（中英混读切分）。`zh-num` 按 `digits="hanzi"` 将参考阿拉伯数字转汉字读法后计分。

## 延迟表

- 首字延迟 = 首个非空 `partial` 相对喂入起点的毫秒（离线加速喂入口径，用于稳定性与相对比较；真实实时延迟见 [EV-ASR-013](EV-ASR-013.md) realtime 口径）。RTF = 服务进程 CPU 秒 / 音频秒（`rtf_mode=offline`，2 线程）。

| 子集 | 首字延迟 p50 / p95 (ms) | 首 partial 相对音频结束 p50 (ms) | RTF (CPU s / 音频 s) |
|---|---|---|---|
| `zh-base` | 48.0 / 69.0 | −96.0 | 0.10626 (113.76 / 1070.603) |
| `zh-num` | 22.0 / 26.55 | −43.5 | 0.11825 (13.99 / 118.309) |
| `zh-mix` | 16.0 / 27.75 | −67.5 | 0.11192 (18.37 / 164.138) |
| `zh-proper` | 20.0 / 33.0 | −102.0 | 0.08681 (26.89 / 309.748) |

**TEST-ASR-001 判定**：量化通过条件「每条长句≥1 个 partial，记录首字延迟」。离线加速口径下 346/350 条产出 ≥1 partial；4 条 `zh-base`（012/044/085/131）为空 final——逐条核查为极低能量（012 rms 0.0027，实质静音）或长起始静音（085 1234 ms、131 2215 ms），属语料声学异常而非链路缺陷；在 realtime 长句夹具 [EV-ASR-013](EV-ASR-013.md) 中 10/10 长句全部产出 partial（p50 首字延迟 1694 ms、p95 2013.65 ms）。按「长句流式输入产生 partial」判定 **PASS（realtime 长句 10/10；离线全量 346/350，4 条异常已披露）**。

## 稳定性表

| 子集 | 终态唯一=1 | `final` 事件 | `error` 事件 | finalize 超时 | 串扰 | `blocked` |
|---|---|---|---|---|---|---|
| `zh-base` | 200/200 | 200 | 0 | 0 | 0 | 0 |
| `zh-num` | 50/50 | 50 | 0 | 0 | 0 | 0 |
| `zh-mix` | 50/50 | 50 | 0 | 0 | 0 | 0 |
| `zh-proper` | 50/50 | 50 | 0 | 0 | 0 | 0 |

双轨终态（endpoint 自发 final + finalize 兜底）竞争后每个 utterance 恰一个终态事件，无重复 final、无 error、无 3 s 超时、无串扰（该四项由 `TEST-ASR-002/005/006` 分别量化，本表为四子集实测稳定性快照）。

## 未测项与缺口

- **未复现 kit ADR-0002 的 13.57% / 32.11% 基线**：原因：未下载该 14M Zipformer zh 权重（用户裁决，DEC-P4-004）；本轮使用本机持久盘 `bilingual-zh-en-int8` 双语流式权重，非同一权重，数字不可直接横比外部基线。
- 4 条 `zh-base` 低能量/长静音音频在离线加速喂入下无 partial，已如实披露并计入 CER，未剔除、未凑数。
- 本候选（sherpa 流式 Zipformer `bilingual-zh-en-int8`）与第二候选（Paraformer-zh int8 非流式）的同集 CER 对比见 V10 #52（OQ-12），不在本文范围。

## 诚实性与边界

- 全部数字为 E4 目标机真链路实测，非 E3 Mock、非外部仓库历史数据；音频、逐帧事件与衍生权重未入 git、未上云。
- 真人 CER 与合成 CER 分表报告，不合并；`rtf_mode=offline` 的加速喂入延迟不冒充实时延迟。
- 所有指标可追溯到 `asr_metrics.py` 的 `units()`/`cer()`/`summarize()`/`rtf()`/`first_char_retention()` 与 `asr_normalize.py`（见 `docs/19`「脚本实现映射」）。

## 结论

`TEST-ASR-001` 按冻结口径 **PASS**（realtime 长句 10/10 ≥1 partial 并记录首字延迟 p50/p95；离线全量 346/350，4 条声学异常已披露）。四子集 CER、延迟、RTF、稳定性总表按 `docs/19` 报告口径落定，供 #52 OQ-12 选型对比与 P4 门禁复核。
