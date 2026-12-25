# P0 项目基线报告

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[Git 与仓库基线](#git-与仓库基线) · [模型资产基线与哈希](#模型资产基线与哈希) · [工具链与系统依赖基线](#工具链与系统依赖基线) · [架构决策与领域基线](#架构决策与领域基线) · [OQ 裁决与基线收口](#oq-裁决与基线收口) · [P0 原始证据完整性](#p0-原始证据完整性) · [进入 P1 前的基线结论](#进入-p1-前的基线结论)


本报告固化 DIIS 0.3 在进入 P1 之前的代码、依赖环境、外部参考仓库、模型资产与接口决策基线。基线是后续所有阶段做回归对比、偏差审查和变更追责的起点。P0 未进入任何编码实施。

## Git 与仓库基线


### DIIS 主仓库


| 项目 | 基线值 | 证据 |
|---|---|---|
| 工作目录 | `/home/chjlxxc/CodeBuddy/DIIS-audio-agent` | — |
| 远端仓库 | `Oshibuki/DIIS-audio-agent`（GitHub） | E4：`gh` 创建 Issue #1–#14 所属仓库 |
| 当前分支 | `main` | E4：`git log` / `git status` |
| 设计评审基线 Commit | **`35f6afa`**（提交说明：`docs: 完成 grill-with-docs 设计评审（ADR-010 至 ADR-016）与开发路线行动纲要`） | E4：`git log --oneline -2`（35f6afa → 4b4d514） |
| 远端基线 Commit | `4b4d514`（`origin/main`，提交说明：`导入项目文档骨架`） | E4：`origin/main` 与本地相差 1 个 commit（即基线 commit `35f6afa` 未 push，符合 Q21「本地 commit 不 push」约定） |
| P0 交付物提交状态 | **尚未 commit、未 push**。P0 新增/修改文件保留在工作区，等待 P0 Documentation Gate 人工签字通过后再做一次本地 P0 commit，并关闭 GitHub Issue #1 | 符合 Q21 与 `docs/16` 第 9 节规则 |

### GitHub Issues 基线（追踪用途，非权威状态源）


在 `Oshibuki/DIIS-audio-agent` 已创建 **#1（P00）至 #14（P13）** 共 14 个阶段 Issue，并使用 `gh --blocked-by` 建立了原生 blocked-by 依赖（已抽查 #7 的 `blockedBy` 为 #5、#6，对应 P4/P5 并行汇入 P6）。映射表已回填 `docs/16` 附录。按 Q21 规则，Issue 仅在对应阶段人工签字通过后关闭；因此 #1 当前保持 **OPEN**，`docs/10` 中 P0 状态写为「待人工验收签字」。

### Chotu kit 外部参考仓库基线（只读）


| 项目 | 基线值 | 证据 |
|---|---|---|
| 路径 | `/home/chjlxxc/CodeBuddy/chotu-cn-coding-agent-kit` | — |
| 远端 | `origin` = `https://github.com/Oshibuki/chotu-tts-audio-agent.git`（fetch/push 同址） | E4：[raw/chotu-git-remotes.txt](raw/chotu-git-remotes.txt) |
| HEAD Commit | **`2d7fea6f17cea0f7115cec0714791ccdc40b7313`** | E4：[raw/chotu-git-head.txt](raw/chotu-git-head.txt)；P0 结束后复测仍一致 |
| 分支 | `feature/g7-g8-g9`（与 `origin/feature/g7-g8-g9` 一致） | E4：[raw/chotu-git-before.txt](raw/chotu-git-before.txt) |
| 调查前工作区状态 | 5 个已修改未暂存文件 + 1 个未跟踪目录：`M runtime/cloud/state_machine.cpp`、`M runtime/turn/live_source.hpp`、`M runtime/turn/wav_source.cpp`、`M runtime/turn/wav_source.hpp`、`M tools/turn/resident_loop.cpp`、`?? tools/soak/` | E4：[raw/chotu-git-porcelain-before.txt](raw/chotu-git-porcelain-before.txt)（176 字节） |
| 调查后工作区状态 | **与调查前 `git status --porcelain=v1` 输出逐字节完全一致**（相等=true）；HEAD 亦未变。事后状态快照采集时设置 `GIT_OPTIONAL_LOCKS=0`，未让 git 获取写索引锁。注意：首次 `git status` 可能刷新 `.git/index` 内 stat 缓存元数据（不改变文件内容与 porcelain 输出），属正常 git 行为 | E4：[raw/chotu-git-porcelain-after.txt](raw/chotu-git-porcelain-after.txt) |
| 预存改动的归属说明 | 上述 5 个修改文件的 mtime 均为 **2026-12-24 15:17–17:00**，早于 P0 调查日（2026-12-25）约 17 小时以上，证明是进入 P0 之前就存在的在途改动，非本次审计产生 | E4：stat 采集记录（[02-源码调查报告](02-SOURCE-AUDIT-REPORT.md)） |

结论：P0 验收准则「仓库 git status 调查前后一致」**满足**（外部 Chotu 仓库工作区状态零变化；DIIS 自身仓库仅新增 P0 证据/生命周期文档及授权范围内的索引/路线登记更新，见 [04-偏差与决策](../../lifecycle/P0/04-DEVIATIONS-AND-DECISIONS.md)）。

### LtVox 上游源码基线（DIIS 实际编译 TTS 的来源）


- 源码目录：`/home/chjlxxc/WorkBuddy/spaces/2026_12_22_21-18-52/ltvox-personal-voice/source/ltvox-esp32c3`
- Git Commit：**`811d669b07eebcf96c9ad2b72fa022823eeef1c5`**（对应 `lotsbiss/ltvox-esp32c3`）
- 许可证：Apache-2.0（根 `LICENSE`），附带 `NOTICE`、`licenses/CMUdict.txt`、`licenses/PYPINYIN.txt`
- 编译方式基线：DIIS 只读引用上述目录的 `main/engine/` 源文件，结合 DIIS 自有桥接 TU 编译进独立 `tts-worker` 进程；不改动该目录任何文件。

## 模型资产基线与哈希


完整哈希表见 [raw/model-weights-sha256.json](raw/model-weights-sha256.json)。本机审计时记录如下（路径在审计机上为绝对路径仅作溯源，DIIS 配置文件按 ADR-016/Q20 使用相对路径、`~`/变量展开或 `search_path`，禁止在代码中硬编码用户名）：

### LtVox TTS 资产（全部就绪）


| 资产（相对 `models/`） | 字节数 | SHA-256（前 16 位摘要，全值见 JSON） |
|---|---|---|
| `speech16.lex` | 1,278,993 | `7a82455a7cdc9c6d…` |
| `u16/acoustic.shared` | 867,820 | `c3d56b0296962ee8…` |
| `u16/vocoder16.bin` | 135,792 | `043e487403eeed85…` |
| `u16/01.spk` | 12,784 | `72fa104c97ad0ee5…` |
| `u16/02.spk` | 12,784 | `1f7e45126250daef…` |
| `u16/03.spk` | 12,784 | `29e865bc05652e56…` |

（上表 SHA-256 为缩略展示，精确校验以 `raw/model-weights-sha256.json` 中的 64 位完整十六进制值为准。）

### ASR / VAD 资产


| 资产 | 状态 | 字节数与 SHA-256（前 16 位） |
|---|---|---|
| 流式中英双语 Zipformer int8 encoder（`bilingual-zh-en-int8/encoder-epoch-99-avg-1.int8.onnx`） | 就绪 | 42,980,793 B / `db6f51551762e40e…` |
| 同模型 decoder（`decoder-epoch-99-avg-1.int8.onnx`） | 就绪 | 3,486,740 B / `4b618d383af304cf…` |
| 同模型 joiner（`joiner-epoch-99-avg-1.int8.onnx`） | 就绪 | 3,228,485 B / `bdda356d6f9b8c2d…` |
| 同模型 `tokens.txt` | 就绪 | 56,317 B / `a8e0e4ec53810e43…` |
| Silero VAD（`~/.dsh/speech-to-text/sensevoice/models/silero/silero_vad.onnx`） | 就绪（但版本窗口参数待 P4 核对） | 1,807,522 B / `a35ebf52fd3ce5f1…` |
| KWS 3M chunk-8（在 `~/.config/Qwen Audio Agent/cache/models/wake-word/...`） | 文件齐（0600 权限，属主可读；`keywords.txt` 为该应用自定义词，DIIS 用自有唤醒词需重配） | 未单独列哈希，位置见 [02-源码调查报告](02-SOURCE-AUDIT-REPORT.md) |
| Chotu 基线 14M Zipformer zh（`encoder.int8.onnx`+`decoder.onnx`+`joiner.int8.onnx`） | **缺失**（原缓存于 `/tmp`，重启清空） | P4 可用上面现成的双语 Zipformer 替代基线，或报批重新下载 14M 到持久目录 |

## 工具链与系统依赖基线


- C++ 编译：GCC/G++ 12.3.0（DIIS `audio-worker` 使用 `-std=c++20`），CMake 3.31.4，Ninja 1.12.1，pkg-config 2.5.1。
- 音频开发库：`libpipewire-0.3-dev` 1.6.4、`libasound2-dev` 1.2.15.3、`libpulse`/`libpulse-simple` 17.0（均含头文件）。
- 运行时音频服务：PipeWire 1.6.4，WirePlumber 0.5.14，`pipewire-pulse` 1.6.4（默认 48 kHz float32le 2ch）。
- Node / 测试：Node.js v22.12.0（托管绝对路径见 [01-环境调查报告](01-ENVIRONMENT-REPORT.md)），Node 内置 `node:test` 为测试运行器（Q14）；Python 3.13.12（项目 `.venv` 指向系统 `/usr/bin/python3`）用于文档脚本 `scripts/finalize.py` 与 `scripts/validate.py`。
- 语言与进程拓扑：TypeScript `voice-runtime` + C++20 `audio-worker`（ADR-011）；UDS + memfd 音频帧 IPC（ADR-011/Q14 路线）；外部 Agent 通过 ACP v1 stdio（`protocolVersion: 1`）接入（ADR-016）。

## 架构决策与领域基线


截至 P0 基线 commit `35f6afa` 已 Accepted 的本次评审 ADR：

- ADR-010（目标平台与非商业本地优先范围）、ADR-011（C++20 audio-worker 语言与 Chotu 外部边界）、ADR-012（P4/P5 并行与 Mock 推进规则）、ADR-013（非语音确认入口：127.0.0.1 Web 0600 token + CLI）、ADR-014（LLM 走 Magpie 网关、`location:"cloud"`、`model` 无默认缺失拒启、禁 Lemonade）、ADR-015（`TEST-SEC-002` 拆 Profile A/B）、ADR-016（通用 ACP v1 Adapter + Agent Profile、跨用户名可移植路径解析、权限只回 once）。ADR 总表见 [ADR 索引](../../adr/ADR-INDEX.md)，行动纲要见 [开发路线与行动纲要](../../docs/16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md)。

## OQ 裁决与基线收口


| Open Question | P0 结论 | 后续承接 |
|---|---|---|
| OQ-01（目标设备 OS/PipeWire/声卡/CPU/RAM/GPU） | **已回答并关闭**。六项全部有 E4 实测数据，详见 [04-硬件能力报告](04-HARDWARE-CAPABILITY-REPORT.md) | 声学 AEC 效果转 RK-01（P3/P6 实测）；USB 声卡未插转 RK-18 |
| OQ-02（Chotu 接口、许可证、流式与取消能力） | **已回答并关闭**。接口、流式回调、取消返回码（sink 非零 → `-15`）、`request_id` 忽略、全局指针/arena 不可重入与许可证边界全部入档，详见 [02-源码调查报告](02-SOURCE-AUDIT-REPORT.md) 与 [03-依赖与许可证报告](03-DEPENDENCY-AND-LICENSE-REPORT.md) | TTS 多实例隔离与桥接按 ADR-011/RK-13 在 P5 落地；14M ASR 权重缺失与 sherpa 头文件补齐转 P4 入口资源审批（RK-14） |

## P0 原始证据完整性


`evidence/p0/raw/` 下保存了全部命令原始输出、JSON 快照与版权文件摘录，共 86 个原始证据与盘点文件（不含清单本身；含用户授权 Genshin 中文训练语料的目录盘点与抽样检查 JSON），每个文件的字节数与 SHA-256 均登记在 [raw/collection-manifest.json](raw/collection-manifest.json)。六份 P0 报告中的 E2/E4 结论均可回溯至该目录中的具体文件。另：用户在 P0 中途明确授权 `/home/chjlxxc/Music/Genshin7.0_CN/中文 - Chinese` 可用于训练（限本机非商业研究、不入库不上云，已登记 EV-P0-007 与 RK-19）。

## 进入 P1 前的基线结论


- 基线已建立且可复现：DIIS `35f6afa`（本地）+ P0 待提交材料；Chotu `2d7fea6`（只读参考，状态前后一致）；LtVox `811d669`（Apache-2.0，权重齐）。
- **P0 尚未通过门禁**：本报告不授予进入 P1 的资格。必须待项目负责人审阅六份报告与 `lifecycle/P0/00–06` 并在 `05-PHASE-ACCEPTANCE.md` 人工签字后，方可执行本地 P0 commit、关闭 Issue #1 并启动 P1。
