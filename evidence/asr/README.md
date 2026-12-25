# asr 证据

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[状态](#状态) [目录结构](#目录结构) [工具](#工具)

## 状态

E3 + E4 前置覆盖：P4-V1 的 fake 引擎端到端链路见 [EV-ASR-001](EV-ASR-001.md)（E3）；P4-V6 目标机 sherpa 构建与独立推理自检见 [EV-ASR-002](EV-ASR-002.md)（E4，前置证伪 RK-14，不接入服务、不产 CER）。`prime`/`release`/`reset` 在 V1 明确 `UNSUPPORTED`，真引擎接入服务、CER/准确率与四子集 E4 实测仍属 V7–V10。记录格式见 [模板](../../templates/EVIDENCE-RECORD-TEMPLATE.md)。

证据编号分配：`EV-ASR-001`=V1 假引擎 E3，`EV-ASR-002`=V6 sherpa 自检 E4，`EV-ASR-003..006` 预留给 V9 四子集 E4 实测。

## 目录结构

| 路径 | 内容 | 入 git |
|---|---|---|
| `EV-ASR-00N.md` | 证据记录（命令、判定、指标摘要） | 是 |
| `raw/EV-ASR-00N-metrics.json` | 度量脚本产出的结构化指标 | 是 |
| `raw/EV-ASR-00N.stdout.txt` | 服务与执行器 stdout | 是 |
| `raw/EV-ASR-00N-events.jsonl` | 逐事件日志（体积大、含逐帧时间戳） | 否 |

## 工具

- 文本归一化：`scripts/acceptance/asr_normalize.py`（报告须附脚本哈希，度量输出已内嵌 `normalizer_sha256`）
- 指标：`scripts/acceptance/asr_metrics.py`（CER、首字延迟、首 partial 位置、final 唯一性、串扰、首字保留率、RTF）
- 目标机一键执行：`scripts/acceptance/asr_e4_run.sh`，手册见 [asr-device-acceptance.md](../../scripts/acceptance/asr-device-acceptance.md)
- 语料清单 Schema：`schemas/asr/corpus-manifest.schema.json`（样例见 `tests/fixtures/asr/manifest-sample.json`）
