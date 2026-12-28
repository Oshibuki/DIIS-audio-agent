# P5 TTS Provider — Next Phase Handoff

> 文档版本 0.5.0 ｜ 状态：已生效（P5 门禁 2026-12-26 人工签字通过） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [交接给 P6](#交接给-p6)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P5 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | WorkBuddy AI（P5-V1..V13 实施工单代理） |
| 关联任务 | P5.1; P5.2; P5.3; P5.4 |
| 关联 ADR | [ADR-020](../../adr/ADR-020-TTS-SERVICE-REVISION-AND-PLAYBACK.md)，索引见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-TTS-001, TEST-TTS-002, TEST-TTS-003, TEST-TTS-004, TEST-TTS-005, TEST-TTS-006, TEST-TTS-007 |
| 相关 Commit | V1..V12 合并链 `3955877`..`fdca642` + 评审修复 A/B；V13 本收尾提交（未 push） |

## 交接给 P6

状态：**交接已生效**——`lifecycle/P5/05-PHASE-ACCEPTANCE.md` 已于 2026-12-26 经项目负责人签字通过（APPROVED）；**P6 入口条件（P4 与 P5 均签字通过）已满足**。P6 按自身节奏发布规格工单后即可开工实现类切片。

| 项 | 内容 |
|---|---|
| 已完成 | P5.1–P5.4 全量：`diis-tts-ltvox-service` 独立进程（UDS 控制面 `0700`+`SO_PEERCRED`、memfd ring 数据面、`tts.open/ring/speak/end/cancel/stats/close` 全消息语义）、`ITtsEngine`/`FakeTtsEngine`/`LtVoxEngine`（上游 pin `811d669` 只读桥接、三声线、拒启强校验）、FIFO 段队列 + 未提交 revision 窗口 + `attempt_id` 中止令牌、session 级取消与 `-15` 三态单点判定、单一可重置看门狗（首包 3 s/块间 2 s）与负码逐码映射、服务出口 16k→24k/48k 确定性重采样、`src/tts/` TS 客户端与 `spawnTtsService`/`config.ts` 路径解析、`pipewire_playback_sink`（`PW_DIRECTION_OUTPUT`）+ `BackpressureSubmitter`（200 帧逻辑水位）+ `PlaybackSinkCore` generation 过滤 + `FrontierMonitor` 与 `tts_playback_harness`、`TEST-TTS-001..007` 全 PASS（E4 001/002/004/006/007 + E3 003/005）、一键 E4 脚本族与离线评估工具链（冻结 120 条语料、CER/RTF/响度归一盲包/盲听评分工具）、负责人 160 条盲听回收与 OQ-12 TTS 侧选型（`ltvox-03`，DEC-P5-010）、`EV-TTS-001..010` 证据台账 |
| 未完成与已知问题 | **P5 门禁已于 2026-12-26 签字 APPROVED**（[05](05-PHASE-ACCEPTANCE.md)，issue #55/#6 关闭与 push 均经授权）；保留人工复核位：盲听 23 条 ≤2 分根因复听（现为「起草待复听」）、答题表联署、OQ-12 关闭动作（归负责人后续处置，不阻塞交接）；E4-006/007 主观听感留人工复核位（用户音量 ~5% 限制，为既有用户设置，验收工具一律只读不改）；LtVox 无语速（DEC-P5-001，`rate≠1.0` 拒 `UNSUPPORTED`）、固定 3 声线不克隆不微调；E4 证据构建基线为 fix-b 区间构建（`97b0a18`..`39861ad`），合并后 tip 冒烟复跑一致（03 报告注记）；OQ-12 整体保持 Open（TTS/ASR 两侧结论均已给出，关闭时机归负责人）；RK-04/13/19 已缓解、保持 Open 披露 |
| 下阶段输入 | P2 冻结契约（`TtsServiceProvider`/`TtsSession`/`TtsEvent` 公开签名 P5 零改动）；`src/tts/`（`provider.ts`/`spawn.ts`/`protocol.ts`/`config.ts`）与 `native/services/tts-ltvox/`；`native/audio-worker/core/playback_driver.*` 播放底座与 `cli/tts_playback_harness.cpp`；`adr/ADR-020`（决策 7：Playback Lease 多源仲裁与 Protected Barge-in 归 P6/P7）、`docs/05` 段完成事件规则、`docs/20`/`docs/21`；`adr/ADR-004` 已冻结的 `AECProvider` 接口与插话保护规则；`evidence/tts/` 全部证据与 `scripts/acceptance/` 工具链；`lifecycle/P0/RISK-REGISTER.md`（RK-12/13/18 对 P6 有直接约束） |
| 更新清单 | 本切片已完成：`lifecycle/P5/00–04` 收口、`05` 送签稿、`06` 交接、`docs/11`/矩阵/`docs/13` EV 回填与一致性终检、RK 缓释更新（`lifecycle/P0/RISK-REGISTER.md`）、`finalize.py` 重建索引与追踪矩阵；**签字通过后追加（已执行，2026-12-26）**：状态镜像四文件同步为 P5 已通过口径、`docs/10` P5 行、`docs/16` P05 行、issue #55/#6 关闭与 push |

P6 实施提示（源自 P5 实现）：

1. **TTS 接口已冻结，P6 不要改公开类型**：对外以 `schemas/diis-v0.3.schema.ts` 的 `TtsServiceProvider`/`TtsSession`/`TtsEvent` 为准；`registerTtsServiceProvider()`/`spawnTtsService` 为注册与托管入口；`capabilities()` 如实声明（无克隆/微调/语速；`output_formats` 16/24/48k mono s16le）。`TtsSegment.text` 为**全量快照** revision 语义（DEC-P5-003：未发 audio 前可替换，之后拒绝）——P6/P8 编排层切句后按 P8 标准用法（`segment_id`+`revision:1`+`final:true`）喂入即可，勿实现自动切句。
2. **播放切换只走 generation，绝不用 `explicit_stop()` 做段间/引擎间切换**：`PlaybackController` 的 `StopAccepted` 不可逆（P3 冻结件），`explicit_stop()` 仅终结整个播放会话且「停止被接受≠物理静音」（真机实测停止后 193/194 帧仍播出，`physical_silence_claimed` 恒 `false`）。段边界切换以 `playback_generation+1` 过滤旧代（`TEST-TTS-007` E4 已证写出时刻零重叠）；P6 的 AEC/插话若需「立即静音」语义，须新设计（帧级淡出/断流），不要复用 stop。
3. **背压纪律**：提交前用 `BackpressureSubmitter` 逻辑水位（200 帧 < 物理环 256 帧）预检，任何路径不 push 满环（`FrameRing` 满环 drop-oldest 会静默丢语音）；`dropped` 增量恒 0 是既有 E4 硬线，P6 新增播放消费者必须沿用水位门控。
4. **每 TTS session 独占 OS 进程（RK-13 永久约束）**：LtVox 上游非重入（全局 arena/`request_id` 被忽略），P6 不得为省资源在同进程起第二引擎实例；`TEST-TTS-007` 的双进程隔离断言可作 P6 组合场景（切换+插话）的回归护栏。
5. **PipeWire 目标机实况（P5-V7 教训，直接影响 P6 AEC POC）**：本机 PipeWire 1.6.4 + WirePlumber 0.5.14 对 Playback 与 Record 流覆盖全部三种显式目标机制（`target.object`/`node.target`/`connect(remote_node)`，`pw-play --target` 亦被重路由）——需要定向路由时用 `pw-link` 对**仅自建流端口**重连（默认路由与持久配置零改动，沿用 `tts-playback-selftest.sh` 手法）。OQ-07（PipeWire echo-cancel module vs 进程内 WebRTC APM）按计划在 P6 POC 裁决；RK-18：物理 USB/耳机载体缺失，P6 耳机低回声自动插话增量用例同样受硬件限制，需沿用 Profile V 类替代口径或另行请示。
6. **设备与评估串行纪律（RK-12）**：E4 物理播放、离线评估与盲听一律串行，E4 前确认评估/盲听进程退出（`pgrep` 进 preflight，沿用 `scripts/acceptance/tts-e4-preflight.sh` 的 `e4_run_driver`）；`npm run check` 前须先 `test:native` 构建（6 例单测依赖 native 产物，报 `build native first` 即此顺序问题）。
7. **诚实性边界**：E3 不冒充 E4、离线 `rtf_mode=offline` 数字不冒充实时首包；盲听分数只来自负责人本人录入；LtVox（AISHELL-3 CC BY-NC-ND 4.0）与 Genshin 语料全部限本机非商业研究（ADR-010/RK-04/RK-19），P6 若引入新模型先过许可证登记再动代码。
