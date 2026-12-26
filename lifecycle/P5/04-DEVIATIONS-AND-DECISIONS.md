# P5 TTS Provider — Deviations And Decisions

> 文档版本 0.3.1 ｜ 状态：In Progress ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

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
| 相关 Commit | N/A |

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
