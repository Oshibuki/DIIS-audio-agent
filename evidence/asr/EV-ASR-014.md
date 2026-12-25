# EV-ASR-014 P4-V9 目标机 E4 实测：TEST-ASR-004 Prime 预滚（按冻结字面口径 FAIL，提请口径裁决）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与实测](#判据与实测) · [根因诊断](#根因诊断) · [命令与原始输出](#命令与原始输出) · [结论与裁决建议](#结论与裁决建议)

## 范围

P4-V9（[#51](https://github.com/Oshibuki/DIIS-audio-agent/issues/51)）目标机 E4 证据，等级 E4，对应 `docs/11` `TEST-ASR-004`（Prime 预滚）与 `docs/19`「首字保留率」冻结口径：同一批 clip 各跑「有 prime」与「无 prime」两遍，比较 `final` 归一化文本首字符是否与参考首字符一致；保留率 = 有 prime 时一致条数 / 总数，要求 ≥95%，并同时报告无 prime 基线。

## 判据与实测

- 夹具：`zh-base` 前 30 条；「有 prime」`--preroll-ms 300`（300 ms 预滚缓冲 + `asr.prime`），「无 prime」`--preroll-ms 0`；两遍均 `--pace offline`、`digits=keep`。

| 指标 | 实测 | 冻结阈值 |
|---|---|---|
| 有 prime 首字保留率（vs 参考首字符） | **0.600** (18/30) | ≥0.95 |
| 无 prime 首字保留率（基线） | **0.600** (18/30) | 须同时报告 |
| 有 prime − 无 prime 差值 | **0.000** | — |
| 两遍 `final` 文本完全相同 | **30/30** | — |
| 两遍 partial 事件数完全相同 | **30/30** | — |
| 两遍平均 partial 数 | 8.97 / 8.97 | — |

**按冻结字面口径（vs 参考首字符 ≥95%）：0.600 < 0.950，判定 FAIL。** 不伪造 PASS、不放宽阈值、不更换更易子集凑数。

## 根因诊断

1. **prime 机制本身无首字丢失**：`AsrSession::claim()` 在 `from_primed` 时执行 `replay_pre_roll()`，把预滚缓冲的 300 ms 帧完整重放给引擎；有 prime 与无 prime 的 30/30 final 与 partial 数完全一致（delta = 0.000），说明 prime 预滚没有引入任何首字帧丢失，也未改变识别结果。
2. **0.600 来自模型首字识别准确率，而非 prime 缺陷**：逐条比对显示不一致项为同音字/近音字识别误差（如 `战→占`、`台→他`、`次→四`、`夷→咦`、`尾→为`），以及 1 条极低能量音频 `zh-base-012`（final 为空，CER 1.0）。这与 `zh-base` 整集 CER 0.21017、首字保留率 0.695 的数量级一致；合成子集 `zh-num`/`zh-mix` 的首字保留率为 0.94（[EV-ASR-011](EV-ASR-011.md)），同样未达 0.95。
3. **口径语义偏差**：`docs/19` 将「首字保留率」定义为「final 首字符与参考首字符一致率 ≥95%」，实则度量了模型首字识别准确率；而 `TEST-ASR-004` 的测试意图是「起声后 prime 再 push，首字不丢」，即 prime 缓冲相对无 prime 基线不丢失首字帧。当前真实模型 + CV 难句条件下，字面 95% 阈值不可达，且该阈值与 prime 机制是否可靠无关（delta=0 已证明 prime 可靠）。

## 命令与原始输出

```bash
export MODEL_DIR=<持久盘>/bilingual-zh-en-int8
.venv/bin/python scripts/acceptance/asr_e4_tests.py --phase prime
```

原始输出：`evidence/asr/raw/EV-ASR-014-prime.json`（汇总）、`EV-ASR-014-primed.stdout.txt` / `EV-ASR-014-noprime.stdout.txt`（逐条 `CLIP_JSON`）、`-metrics.json`、`-cpu.json`；逐帧 `*-events.jsonl` 不入 git。`normalizer_sha256=4a7e4abbb2dc3fd2efde369e400f745d165fdec2c798f92073428347523e0dc1`。

## 结论与裁决建议

- **按冻结口径判定：FAIL（0.600 < 0.950）**，如实登记至 `docs/11` 与 `lifecycle/P4/03-TEST-REPORT.md`，P4 门禁保持打开。
- **裁决建议（DEC-P4-015，提请项目负责人）**：将 `TEST-ASR-004` / `docs/19` 的「首字保留率」口径修订为「有 prime 相对无 prime 基线不劣化（首字帧经 `replay_pre_roll()` 完整回放、两遍 final/partial 一致、delta ≥ 0）」，并继续把 vs 参考首字符一致率作为**模型首字准确率**单独报告（不设 ≥95% PASS 线）。按此修订口径，本轮 delta=0.000、30/30 final 一致，可判 PASS；但**在负责人签字修订口径前，维持 FAIL，不擅自改判**。
