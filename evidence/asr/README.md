# asr 证据

> 文档版本 0.3.4 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) [目录结构](#目录结构) [工具](#工具)

## 状态

E3 + E4 覆盖：P4-V1 假引擎链路 [EV-ASR-001](EV-ASR-001.md)（E3）；P4-V6 sherpa 独立自检 [EV-ASR-002](EV-ASR-002.md)（E4）；V2/V3 的 `TEST-ASR-005/006/007/008` 与崩溃重连补充见 `EV-ASR-005..008.md` 与 `EV-ASR-006-RECOVERY.md`（E3）；P4-V7 真引擎接入与 endpoint 双轨自测见 [EV-ASR-010](EV-ASR-010.md)（E4，不产 CER、不冒充 V9 正式 TEST PASS）；P4-V9 目标机 E4 实测见 `EV-ASR-011..019.md`（`TEST-ASR-001/002/003/009` PASS，`TEST-ASR-004` 按 DEC-P4-015 修订口径判 PASS（原字面口径 FAIL 留痕于 EV-ASR-014），四子集分次运行 `EV-ASR-016..019`）；P4-V10 第二候选同集对比见 [EV-ASR-020](EV-ASR-020.md)（E4，Paraformer-zh int8 非流式，同集 CER 与 OQ-12 ASR 选型数据，流式指标 `N/A (non-streaming)`，非 TEST ID）。四子集清单见 [corpus/](corpus/README.md)。记录格式见 [模板](../../templates/EVIDENCE-RECORD-TEMPLATE.md)。

证据编号分配（DEC-P4-012）：`EV-ASR-001`=V1 E3，`EV-ASR-002`=V6 自检 E4，`EV-ASR-005/007/008`=V2 E3，`EV-ASR-006`/`EV-ASR-006-RECOVERY`=V3 E3，`EV-ASR-010`=V7 真引擎接入自测 E4；`EV-ASR-011..015`=V9 正式 `TEST-ASR-001/002/003/004/009` 汇总证据，`EV-ASR-016..019`=V9 四子集（`zh-base`/`zh-num`/`zh-mix`/`zh-proper`）分次运行输出；`EV-ASR-020`=V10 第二候选同集对比（非 TEST ID）；`EV-ASR-003/004` 不再使用（避免与旧映射及 `005/006` 冲突）。

## 目录结构

| 路径 | 内容 | 入 git |
|---|---|---|
| `EV-ASR-00N.md` | 证据记录（命令、判定、指标摘要） | 是 |
| `raw/EV-ASR-00N-metrics.json` | 度量脚本产出的结构化指标 | 是 |
| `raw/EV-ASR-00N.stdout.txt` | 服务与执行器 stdout | 是 |
| `raw/EV-ASR-00N-events.jsonl` | 逐事件日志（体积大、含逐帧时间戳） | 否 |

## 工具

- 文本归一化：`scripts/acceptance/asr_normalize.py`（报告须附脚本哈希，度量输出已内嵌 `normalizer_sha256`）
- 指标：`scripts/acceptance/asr_metrics.py`（CER、首字延迟、首 partial 位置、final 唯一性、串扰、首字不劣化、模型首字准确率（观察项）、RTF）
- 目标机一键执行：`scripts/acceptance/asr_e4_run.sh`，手册见 [asr-device-acceptance.md](../../scripts/acceptance/asr-device-acceptance.md)
- 语料清单 Schema：`schemas/asr/corpus-manifest.schema.json`（样例见 `tests/fixtures/asr/manifest-sample.json`）
- 第二候选同集对比：`scripts/acceptance/asr_paraformer_compare.py` + 独立离线运行器 `native/services/asr/cli/asr_offline.cpp`（`build/native-sherpa/services/asr/diis-asr-offline`，仅 `DIIS_BUILD_SHERPA_ASR=ON` 构建），输出 `raw/EV-ASR-020-summary.json` 与逐条假设 `raw/EV-ASR-020-<subset>-clips.json`
