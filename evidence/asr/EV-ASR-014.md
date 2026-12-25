# EV-ASR-014 P4-V9 目标机 E4 实测：TEST-ASR-004 Prime 预滚（按 DEC-P4-015 修订口径 PASS）

> 文档版本 0.2.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与实测](#判据与实测) · [根因诊断](#根因诊断) · [命令与原始输出](#命令与原始输出) · [结论与裁决建议](#结论与裁决建议)

## 范围

P4-V9（[#51](https://github.com/Oshibuki/DIIS-audio-agent/issues/51)）目标机 E4 证据，等级 E4，对应 `docs/11` `TEST-ASR-004`（Prime 预滚）。按 DEC-P4-015（2026-12-25 批准）修订后的 `docs/19` 口径：同一批 clip 各跑「有 prime」与「无 prime」两遍，通过条件为**首字不劣化**（两遍 `final` 归一化文本与 partial 事件数逐条一致、首字一致条数 delta ≥ 0）；`final` 首字符与参考首字符的一致率作为**模型首字准确率**观察项单报、不设通过线。原字面口径（一致率 ≥95%）的实测结果与 FAIL 事实在本文保留留痕。

## 判据与实测

- 夹具：`zh-base` 前 30 条；「有 prime」`--preroll-ms 300`（300 ms 预滚缓冲 + `asr.prime`），「无 prime」`--preroll-ms 0`；两遍均 `--pace offline`、`digits=keep`。

| 指标 | 实测 | 修订口径判据（DEC-P4-015） |
|---|---|---|
| 模型首字准确率（有 prime，vs 参考首字符） | **0.600** (18/30) | 观察项，不设线 |
| 模型首字准确率（无 prime 基线） | **0.600** (18/30) | 观察项，须同时报告 |
| 有 prime − 无 prime 差值（delta） | **0.000** | ≥ 0 |
| 两遍 `final` 文本完全相同 | **30/30** | 30/30 |
| 两遍 partial 事件数完全相同 | **30/30** | 30/30 |
| 两遍平均 partial 数 | 8.97 / 8.97 | — |

**原字面口径（vs 参考首字符 ≥95%）：0.600 < 0.950，按字面判 FAIL；该 FAIL 事实保留留痕，不伪造、不删除。**

**按 DEC-P4-015 修订口径（2026-12-25 项目负责人批准）：PASS** —— 有/无 prime 30/30 final 文本与 partial 数完全一致、delta = 0.000 ≥ 0，首字帧经 `replay_pre_roll()` 完整回放、无丢失。模型首字准确率（0.600）作为观察项单报，不设通过线。

## 根因诊断

1. **prime 机制本身无首字丢失**：`AsrSession::claim()` 在 `from_primed` 时执行 `replay_pre_roll()`，把预滚缓冲的 300 ms 帧完整重放给引擎；有 prime 与无 prime 的 30/30 final 与 partial 数完全一致（delta = 0.000），说明 prime 预滚没有引入任何首字帧丢失，也未改变识别结果。
2. **0.600 来自模型首字识别准确率，而非 prime 缺陷**：逐条比对显示不一致项为同音字/近音字识别误差（如 `战→占`、`台→他`、`次→四`、`夷→咦`、`尾→为`），以及 1 条极低能量音频 `zh-base-012`（final 为空，CER 1.0）。这与 `zh-base` 整集 CER 0.21017、模型首字准确率 0.695 的数量级一致；合成子集 `zh-num`/`zh-mix` 的模型首字准确率为 0.94（[EV-ASR-011](EV-ASR-011.md)），同样未达 0.95。
3. **口径语义偏差**：`docs/19` 将「首字保留率」定义为「final 首字符与参考首字符一致率 ≥95%」，实则度量了模型首字识别准确率；而 `TEST-ASR-004` 的测试意图是「起声后 prime 再 push，首字不丢」，即 prime 缓冲相对无 prime 基线不丢失首字帧。当前真实模型 + CV 难句条件下，字面 95% 阈值不可达，且该阈值与 prime 机制是否可靠无关（delta=0 已证明 prime 可靠）。

## 命令与原始输出

```bash
export MODEL_DIR=<持久盘>/bilingual-zh-en-int8
.venv/bin/python scripts/acceptance/asr_e4_tests.py --phase prime
# 口径修订后按已提交 raw stdout 重算汇总（不重跑音频）
.venv/bin/python scripts/acceptance/asr_e4_tests.py --recompute-prime
```

原始输出：`evidence/asr/raw/EV-ASR-014-prime.json`（汇总）、`EV-ASR-014-primed.stdout.txt` / `EV-ASR-014-noprime.stdout.txt`（逐条 `CLIP_JSON`）、`-metrics.json`、`-cpu.json`；逐帧 `*-events.jsonl` 不入 git。`normalizer_sha256=4a7e4abbb2dc3fd2efde369e400f745d165fdec2c798f92073428347523e0dc1`。

## 结论

- **最终判定（DEC-P4-015 修订口径，2026-12-25 项目负责人批准）：PASS** —— 有 prime 相对无 prime 基线不劣化（首字帧经 `replay_pre_roll()` 完整回放、两遍 final/partial 30/30 一致、delta = 0.000 ≥ 0）。
- **模型首字准确率（观察项，不设通过线）**：有 prime 0.600 / 无 prime 0.600；与参考首字符不一致项为模型同音字识别误差，非 prime 丢字。
- **留痕**：原 `docs/19` 字面口径（「首字保留率」= vs 参考首字符一致率 ≥95%）下实测 0.600 < 0.950 判 FAIL 的事实与根因诊断完整保留在本文；`docs/11` 与 `lifecycle/P4/03-TEST-REPORT.md` 已按修订口径改判 PASS 并引用 DEC-P4-015。
- **口径修订记录**：`docs/19` 已将该指标拆为「首字不劣化（`TEST-ASR-004` 通过条件，`first_char_no_regression()`）」与「模型首字准确率（观察项，`first_char_retention()`）」，不再用 ≥95% 阈值作为 prime 机制的通过线。
