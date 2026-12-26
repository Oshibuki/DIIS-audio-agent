# P5 TTS Provider — Deviations And Decisions

> 文档版本 0.3.2 ｜ 状态：In Review（DEC-P5-001..010 齐目，待 P5 独立门禁签字复核） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [偏差与决策](#偏差与决策)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P5 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | WorkBuddy AI（P5 规格基线与实施执行者） |
| 关联任务 | P5.1; P5.2; P5.3; P5.4 |
| 关联 ADR | [ADR-020](../../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md)，索引见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-TTS-001, TEST-TTS-002, TEST-TTS-003, TEST-TTS-004, TEST-TTS-005, TEST-TTS-006, TEST-TTS-007 |
| 相关 Commit | 决策落地合并链 `3955877`..`fdca642`（见 [02-IMPLEMENTATION-LOG.md](02-IMPLEMENTATION-LOG.md) 切片索引）；DEC-P5-008/009 落评审修复 B `ec26ddb`，DEC-P5-010 落 #67 定稿 `fdca642` |

## 偏差与决策

| ID | 决策/偏差 | 原因 | ADR | 批准人 |
|---|---|---|---|---|
| DEC-P5-001 | `voice.rate` 仅接受 `1.0`，非 `1.0` 在 `open` 拒绝并返回 `UNSUPPORTED`；声线固定为上游 3 个（`ltvox-01/02/03`）+ `style` 0–3；`REQ-TTS-001` 的「语速」诉求作为已披露偏差，不在 P5 兑现；文本含 `[01]`/`[02]`/`[03]` 标签 reject `INVALID_ARGUMENT` | 上游 `ch8_say_utf8` 公开签名无语速参数，`speed` 属内部私有 `Profile` 布局，桥接改私有字段脆弱；用重采样调速会变调。`TtsVoice` 冻结类型含 `rate` 但上游不支持，故显式拒绝并披露而非伪装支持。文本标签绕过 `open` 声线会破坏 segment 音色归属 | ADR-020 决策 5 | 项目负责人（2026-12-26 质询确认） |
| DEC-P5-002 | 每 session 由 `TtsServiceProvider.open()` 托管 spawn 一个独立 `diis-tts-ltvox-service` 子进程（支持一个 Provider 多 session 各自独占进程）；上游源码经 `LTVOX_UPSTREAM_DIR` 只读引用并校验 pin `811d669`，不 vendor 进 git；`DIIS_BUILD_LTVOX_TTS` 默认 OFF | 上游全局 arena 与 `acoustic`/`vocoder` 绑定非重入、`request_id` 被忽略（RK-13），进程独占是最彻底隔离；二进制名对齐 `docs/03` 已写的 `diis-tts-ltvox-service` | ADR-020 决策 1、2 | 项目负责人（2026-12-26 质询确认） |
| DEC-P5-003 | `TtsSegment.text` 为该 revision 全量快照；revision 替换仅限「尚未发出任何 `audio`」窗口（内部段内中止走 `GENERATING → GENERATING`），已发 `audio` 后更高 revision 由 `speak` reject `INVALID_ARGUMENT`；`final=true` 发一次 `segment_done`、`final=false` 不发；session `cancel()` 为 session 级终止（`CANCELLED`），resolve 后零后续 `TtsEvent`；`mock-tts.ts` 对齐 `final=false` 不发 `segment_done` | 若允许已播前缀的全量快照从头重合成会复读已播句子；`docs/05` 本就规定「已 SUBMITTED 段接受 revision」非法。session cancel 是 `docs/05` 终态迁移，段内 revision 中止不能借用 session cancel 标志（否则误判为取消终止） | ADR-020 决策 3、4 | 项目负责人（2026-12-26 质询确认） |
| DEC-P5-004 | 新增独立 `pipewire_playback_sink`（`PW_DIRECTION_OUTPUT`）补齐 P3 缺失的播放输出端；播放驱动采用 2.0 s 逻辑水位（200 帧）单生产者背压预检使 `dropped`=0，切换与在途取消用 `FrameHeader.generation` 过滤，不用 `explicit_stop` 做切换；修订 `TEST-TTS-002` 判据为「≤2 s（≤200 帧）、`dropped`=0、快合成欠载=0、慢合成欠载如实记录」，同步 `_data.py` 与 `docs/11` | 代码核实 P3 无 PipeWire 输出流；`FrameRing` 满环 drop-oldest 且返回 true 会静默丢未播语音、物理环 256 帧为 2.56 s；`PlaybackController` 的 `StopAccepted` 不可逆无 reset，切换调用会锁死新实例。原 002 前置「慢/快合成」在慢于实时速率下不预缓冲必然欠载，预期「有界不欠载」自相矛盾 | ADR-020 决策 7 | 项目负责人（2026-12-26 质询确认） |
| DEC-P5-005 | `TEST-TTS-001` 补首包延迟 p95 ≤1.0 s 硬线（p50/p95 均记录，标 Proposed；首轮 smoke 后、正式 E4 跑分前允许一次性调整冻结，跑后绝不放宽）；`TEST-TTS-005` 补「cancel resolve 后零后续 `TtsEvent` 且正常取消 `-15` 不映射 `UNAVAILABLE`」；均同步 `_data.py` 与 `docs/11`，不新增 Test ID | 原 `docs/11` 001 无阈值、005 只查「块」而 `docs/05` 要求零 `TtsEvent`。阈值取 3 s 状态机超时的 1/3；按阈值治理纪律，Proposed 值须在正式跑分前冻结且不得为通过放宽 | ADR-020 验收要求 | 项目负责人（2026-12-26 质询确认） |
| DEC-P5-006 | 第二真实候选选 `vits-melo-tts-zh_en`（MIT，159.5 MiB，44.1 kHz，中英混读，无需 `espeak-ng-data`）下载至仓库外持久目录，用本机 sherpa 1.13.8 `OfflineTts` 做离线同集评估（不进实时链路与 007）；`TEST-TTS-007` 按 Q18 用两个独立 OS 进程 LtVox 实例过 E4；MOS 可接受目标线 ≥3.5 | 本机无现成第二中文 TTS 权重；`fanchen-C` 许可证未声明且含 173 MiB `rule.far` 排除，Kokoro 需额外 `espeak-ng-data`，MeloTTS MIT 最干净且无 espeak 依赖；Q18 已允许 007 用两独立实例，第二候选真实选型对比按 `docs/16` 作为 P5 报告项收口 OQ-12 TTS 侧 | ADR-020 迁移策略 / [docs/21](../../docs/21-CHINESE-TTS-QUALITY-SPEC.md) | 项目负责人（2026-12-26 质询确认下载与选型） |
| DEC-P5-007 | `TEST-TTS-001` 首包阈值按 DEC-P5-005 一次性窗口执行冻结：正式 E4 跑分前 `2026-12-26T14:22:47+08:00` 于 `evidence/tts/raw/p5-v8-e4/threshold-freeze.json` 落盘「p95≤1.0 s，Proposed→生效」，保留 Proposed 值未调整；正式跑分（N=30，p50=3.3 ms、p95=5.22 ms）晚于冻结 28 s 开始，跑分后任何不达标一律 FAIL、禁止放宽。同步 `docs/11`/`scripts/_data.py` 判据行 Frozen 口径与矩阵/EV 回填 | 阈值治理纪律（`docs/21` §阈值冻结纪律）要求冻结记录先于跑分且可审计；首轮 smoke（N=6，p95=3.6 ms，`build/` 临时目录，不计入正式样本）确认量级与 Proposed 一致，无调整必要 | DEC-P5-005 / [EV-TTS-003](../../evidence/tts/EV-TTS-003.md) | 依 DEC-P5-005 预授权执行（项目负责人 2026-12-26 质询确认冻结窗口与取值口径） |
| DEC-P5-008 | 评审 P0-1 修正（同轮正式证据修正，不重开 smoke、阈值不变）：`TEST-TTS-007` 重叠样本度量由「提交侧样本区间求交」（对任何实现恒为 0，构造保证、不可证伪）改为「`pw_stream` 逐帧**设备写出时刻**账本的写出墙钟窗口交集 + 逐行新代首写出后旧代写出样本」双重口径（`PlaybackSinkCore::mark_written` 在帧末字节写入 buffer 时记账：写游标稠密、被 pop 丢弃帧不占位、时钟原样记录，CI 用例 `write_clock_ledger_books_only_written_frames_verbatim` 固定）；E4-001/E4-007 于 2026-12-26 17:17/17:19 重跑：007 三轮 overlap=0、stale_written=0、86 项 checks 全真（写出间隔实测 256.03 ms/82.7 µs/281.8 µs），001 现行 p50=3.33/p95=4.96 ms 仍 PASS；原轮证据整体保留 `evidence/tts/raw/superseded-20261226/` 并在 EV-TTS-003/007 标注取代。同轮附带：P1-7 preflight 去工作区专有 glob（只认 `LTVOX_UPSTREAM_DIR`/`LTVOX_MODEL_DIR`，回退 `${XDG_CACHE_HOME:-$HOME/.cache}/diis/ltvox-esp32c3`，缺失给明确指引）、Standards 2.2 `e4_run_driver` 收拢五个 E4 wrapper、2.6 删 `BackpressureSubmitter::clear_stop`（停止信号对本实例终态，新 session 新建 submitter，测试同步改写）、3.3 007 脚本 `nm` 改走 `$SERVICE_BIN`（`$DIIS_E4_BUILD` 派生）、§4.1 `tts-e4-007-driver.ts` 阶段清理入 `finally` | 评审指出原判据「重叠样本=0」由账本生成逻辑保证、与设备行为无关，属证据真实性缺陷；写出时刻口径是 spec/docs/21 原文（写入 PipeWire buffer、同一输出时间区间内重叠）的直接实现。重跑属同轮修正而非新验收轮，不触发阈值重开；旧证据不删除以保证审计链 | issue-55 §E4 链路 / docs/21 §指标定义（切换重叠样本数） / [EV-TTS-007](../../evidence/tts/EV-TTS-007.md) | WorkBuddy AI（修复轮执行者；待项目负责人复核送签） |
| DEC-P5-009 | 评审 P2-11 补跑口径：LtVox style `0/2/3` 全量离线扫描按独立泳道完成（3 声线 × 120 句 × 3 style，各 120/120 成功，平均离线 RTF 0.0099–0.0110 与 style=1 同量级——性能维度四 style 等价，推荐 style 依据转为主观维度，盲听仍按主 style=1 备料）；LtVox 三声线 ×（16k/24k/48k）服务出口参数矩阵经 `tts-eval-service-matrix.ts` 完成（9 泳道 × 120 句全成功，24k/48k 逐条时长误差精确 0、协商格式违例 0，清单 schema 校验入库），**矩阵泳道断言仅时长/格式、CER 不适用**：24k/48k 为同一 16k 确定性合成（`ceil(N16·L/M)`）的重采样输出，重打 CER 无新增信息量；style 间 CER 对比不在本轮工单范围，报告如实标注缺口留待 #67 主观裁决一并处置 | docs/21 §合成参数矩阵与 spec 的矩阵/扫描要求为规格义务；以确定性论证界定 CER 列适用性属口径细化而非缩窄判据；时长/格式是该矩阵可证伪且可复现的硬断言维度 | issue-55 §评测矩阵 / docs/21 §合成参数矩阵、§报告口径表 4 / [P5-V11-EVAL-REPORT](../../evidence/tts/P5-V11-EVAL-REPORT.md) | WorkBuddy AI（修复轮执行者；待项目负责人复核送签） |
| DEC-P5-010 | **OQ-12 TTS 侧选型裁决登记（负责人本人裁决，#67 收口录入，逐字执行）**：0.3 阶段主推荐声线 **`ltvox-03`**（主测 style=1 natural，实时链路 `LtVoxEngine` 服务；盲听可懂度 MOS 4.40，四候选最高、≤2 分仅 2 条）；**MeloTTS 定位 P10 备用切换候选**（不进 P5 实时链路，维持 DEC-P5-006 仅离线同集评估口径）；盲听 160 条评分全部来自负责人本人录入，AI 未编造/未代评；23 条 ≤2 分低分根因为**起草口径**（#67 定稿人按文本模式＋同句 CER 对照归类，全部标注「起草待复听」，待负责人复听确认，分数一律未改动） | 人工盲听为 OQ-12 TTS 侧唯一主观裁决口径（docs/21 §原则3、§盲听规程）；ltvox-03 在总体 MOS、最差子集均衡度（mix 4.30 无短板）与低分密度（2/40）三个披露维度上均为最优，melotts proper 子集 3.10（多音字误读带）明显短板支持其不进实时主链；裁决归属负责人，本 DEC 仅登记 | [EV-TTS-008](../../evidence/tts/EV-TTS-008.md) / [P5-V12-QUALITY-REPORT.md](../../evidence/tts/P5-V12-QUALITY-REPORT.md) / [blind-mos-summary.md](../../evidence/tts/blind-mos-summary.md) / docs/21 §盲听规程 §报告口径 | 项目负责人裁决；WorkBuddy AI 登记（2026-12-26） |
