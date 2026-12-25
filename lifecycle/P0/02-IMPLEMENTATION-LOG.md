# P0 项目基线与只读调查 — Implementation Log

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [记录](#记录)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P0 |
| 阶段状态 | 已通过（2026-12-25 人工签字批准） |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | WorkBuddy AI（P0 只读审计执行者） |
| 关联任务 | P0.1; P0.2; P0.3; P0.4 |
| 关联 ADR | ADR-010 至 ADR-016（见 [ADR 索引](../../adr/ADR-INDEX.md)） |
| 关联测试 | 文档审查（无独立 Test ID） |
| 相关 Commit | 基线 `35f6afa`（未 push）；P0 交付物已于签字后本地提交（不 push） |

## 记录

P0 只读审计已完成并生成全部交付物，且已于 2026-12-25 获项目负责人人工签字批准（见 `05`）。下表前若干行「Commit」列记录的是执行当时的基线状态；全部 P0 交付物在签字后统一做一次本地提交（不 push），精确 commit hash 见 Issue #1 关闭评论与 P1 `01` 输入文件。

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-25 | 前置治理：创建 14 个阶段 GitHub Issues（#1–#14）并设置原生 blocked-by 依赖 | `docs/16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md` | Q21 已批准；回填 Issue 编号与链接映射 | 仅远端新建 Issues 与 DIIS 文档附录更新；代码零改动；Issues 保持 OPEN 至各阶段签字 | `35f6afa` |
| 2026-12-25 | 前置基线：本地提交设计评审成果（36 个文件），未 push | `adr/`、`docs/`、`GLOSSARY.md`、`lifecycle/` 等 | Q21 要求保证 P0 起点干净可追溯 | `main` 领先 `origin/main`（`4b4d514`）1 个 commit | `35f6afa`（未 push） |
| 2026-12-25 | P0.1 / P0.2：只读采集 OS、内核、PipeWire、wpctl、pw-dump、pactl、ALSA、lscpu、内存、GPU、USB、网络、工具链与 env 变量名 | `evidence/p0/raw/*.txt`、`pw-dump.json`、`audio-nodes-summary.json` 等 | 回答 OQ-01 并形成环境原始快照 | 外部仓库与系统配置零修改；未读取密钥值；未录音未播放 | N/A（未提交） |
| 2026-12-25 | P0.3：只读审计 Chotu kit（git HEAD/分支/porcelain 前后对比、目录树、构建脚本、`ports.hpp`、`ltvox_tts`、`g6_bridge`）与 LtVox 上游源码及许可证 | `evidence/p0/raw/kit-*`、`chotu-git-*`、`ltvox-*`、`02-SOURCE-AUDIT-REPORT.md` | 回答 OQ-02 并确定 ADR-011 下的外部适配边界 | 发现 kit 无 CMake、预存 5 个修改+`tools/soak/`、LtVox 封装忽略 `request_id` 且全局指针/arena 非重入、`/tmp/g2` 丢失；Chotu 前后 porcelain 逐字节一致 | N/A（未提交） |
| 2026-12-25 | P0.4：盘点依赖头文件、系统库版权、模型权重 SHA-256 与 ASR/KWS/VAD 存量、语料池精确构成、本地服务与 ACP Agent 可执行文件 | `evidence/p0/raw/model-weights-sha256.json`、`corpus-stats.json`、`cv-*-stats.json`、`03-DEPENDENCY-AND-LICENSE-REPORT.md` | 核查 P4/P5 模型可用性、许可证与隐私测试约束 | 查实 14M 基线 ASR 权重缺失但 `bilingual-zh-en-int8` 完整可用、LtVox 权重齐、sherpa 缺头文件、Magpie 未运行、FlClash TUN 存在 | N/A（未提交） |
| 2026-12-25 | 汇总六份 P0 报告、风险登记、00–06 生命周期记录，更新 `docs/13`、`docs/10`、`docs/16` 登记并跑 finalize/validate | `evidence/p0/01–06*.md`、`lifecycle/P0/*.md`、`docs/13`、`docs/10`、`docs/16` | 完成 Documentation Gate 材料并停在人工签字点 | OQ-01、OQ-02 标记已关闭；P0 先标「待人工验收签字」，经 AskUserQuestion 获用户明确批准后回填签字 | 签字后统一本地提交 |
| 2026-12-25 | 响应用户中途补充授权：只读盘点 `/home/chjlxxc/Music/Genshin7.0_CN/中文 - Chinese`（可用于训练）并写入 03 报告、RISK-REGISTER、docs/13、docs/16 | `evidence/p0/raw/genshin-corpus-*.json`、`03-DEPENDENCY-AND-LICENSE-REPORT.md`、`RISK-REGISTER.md` | 将用户授权的训练语料正式纳入项目资产基线并锁定版权/清洗边界 | 目录全程只读（未播放/未训练）；确认 193,353 对 wav+lab（91 GiB）及占位符文本风险，登记 EV-P0-007 与 RK-19，并缓解 RK-11 的 `zh-proper` 来源 | 签字后统一本地提交 |
| 2026-12-25 | P0 门禁批准与收尾：回填 `05` 签字记录，响应「无 USB 声卡需修订验收口径」新建 ADR-017 并同步 `docs/11`、`tests/acceptance-test-matrix.md`、`scripts/_data.py`、`docs/16`、`ADR-INDEX` | `lifecycle/P0/05`、`adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md`、`docs/11`、`scripts/_data.py` | 用户明确选择「批准通过并进入 P1」与「没有，需修订验收口径」 | P0 本地 commit（不 push）后关闭 Issue #1，随后启动 P1 文档审查 | 见 Issue #1 关闭评论 | 
