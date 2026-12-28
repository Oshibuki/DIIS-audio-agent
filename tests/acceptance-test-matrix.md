# 验收测试矩阵

> 文档版本 0.4.3 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../docs/00-DOCUMENT-INDEX.md)

**目录**：[矩阵](#矩阵)

详情见 [验收规范](../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)。

注：`TEST-AUD-004` 自 [ADR-017](../adr/ADR-017-TEST-AUD-004-HOTPLUG-CRITERIA.md) 起拆分 Profile U（物理 USB 拔插）与 Profile V（无 USB 声卡时的专用 PipeWire 虚拟节点断连重建替代口径）；当前硬件无 USB 声卡，`TEST-AUD-004` 按 Profile V 判 **PASS (Profile V per ADR-017)** 并保留 **Profile U physical USB: NOT COVERED**（RK-18 Open）；`TEST-ASR-004` 按 DEC-P4-015 修订口径（首字不劣化）判 PASS，原字面口径 0.600<0.950 的 FAIL 事实在 `EV-ASR-014` 留痕。P3 六行与 P4 九行已按签字/自检结果回填，其余阶段仍为 PLANNED（2026-12-25）。

注：`TEST-SEC-002` 自 [ADR-015](../adr/ADR-015-SEC-002-PRIVACY-CRITERIA.md) 起拆分为 Profile A（默认配置无音频外发 + 授权白名单上游）与 Profile B（纯本地离线 profile 公网出站连接=0）两条判据（2026-12-25，解决原文「无音频外发」与「云端连接=0」的矛盾）。

## 矩阵

| Test ID | 阶段 | 目标 | 设备 | 状态 | Evidence |
|---|---|---|---|---|---|
| TEST-CON-001 | P2 | Provider Interface 一致性 | 否 | PASS | [EV-CON-004](../evidence/contracts/EV-CON-004.md) |
| TEST-CON-002 | P2 | Event Envelope | 否 | PASS | [EV-CON-005](../evidence/contracts/EV-CON-005.md) |
| TEST-CON-003 | P2 | Idempotency | 否 | PASS | [EV-CON-006](../evidence/contracts/EV-CON-006.md) |
| TEST-CON-004 | P2 | Generation 隔离 | 否 | PASS | [EV-CON-007](../evidence/contracts/EV-CON-007.md) |
| TEST-CON-005 | P2 | Epoch fencing | 否 | PASS | [EV-CON-008](../evidence/contracts/EV-CON-008.md) |
| TEST-CON-006 | P2 | Session Lifecycle | 否 | PASS | [EV-CON-009](../evidence/contracts/EV-CON-009.md) |
| TEST-CON-007 | P2 | Cancellation | 否 | PASS | [EV-CON-010](../evidence/contracts/EV-CON-010.md) |
| TEST-CON-008 | P2 | Capability Negotiation | 否 | PASS | [EV-CON-011](../evidence/contracts/EV-CON-011.md) |
| TEST-CON-009 | P8 | Context 只记录交付内容 | 否 | PLANNED | — |
| TEST-AUD-001 | P3 | 连续采集 30 分钟 | 是 | PASS | [EV-AUD-001](../evidence/audio/EV-AUD-001.md) |
| TEST-AUD-002 | P3 | Sample Cursor 单调 | 是 | PASS | [EV-AUD-002](../evidence/audio/EV-AUD-002.md) |
| TEST-AUD-003 | P3 | Discontinuity | 否 | PASS | [EV-AUD-003](../evidence/audio/EV-AUD-003.md) |
| TEST-AUD-004 | P3 | Hotplug | 是 | PASS | [EV-AUD-004](../evidence/audio/EV-AUD-004.md)（Profile V per ADR-017；Profile U physical USB: NOT COVERED，RK-18 Open） |
| TEST-AUD-005 | P3 | Generation 递增 | 是 | PASS | [EV-AUD-005](../evidence/audio/EV-AUD-005.md)（E3 佐证 + E4 本机 Profile V；Profile U physical USB: NOT COVERED） |
| TEST-AUD-006 | P3 | Bounded Queue | 否 | PASS | [EV-AUD-006](../evidence/audio/EV-AUD-006.md) |
| TEST-ASR-001 | P4 | Partial | 是 | PASS | [EV-ASR-011](../evidence/asr/EV-ASR-011.md) |
| TEST-ASR-002 | P4 | Final | 是 | PASS | [EV-ASR-012](../evidence/asr/EV-ASR-012.md) |
| TEST-ASR-003 | P4 | Streaming | 是 | PASS | [EV-ASR-013](../evidence/asr/EV-ASR-013.md) |
| TEST-ASR-004 | P4 | Prime 预滚 | 是 | PASS | [EV-ASR-014](../evidence/asr/EV-ASR-014.md)（DEC-P4-015 修订口径：首字不劣化；模型首字准确率 0.600 为观察项） |
| TEST-ASR-005 | P4 | Claim 归属 | 否 | PASS | [EV-ASR-005](../evidence/asr/EV-ASR-005.md) |
| TEST-ASR-006 | P4 | Finalize 超时 | 否 | PASS | [EV-ASR-006](../evidence/asr/EV-ASR-006.md) |
| TEST-ASR-007 | P4 | Release | 否 | PASS | [EV-ASR-007](../evidence/asr/EV-ASR-007.md) |
| TEST-ASR-008 | P4 | Reset | 否 | PASS | [EV-ASR-008](../evidence/asr/EV-ASR-008.md) |
| TEST-ASR-009 | P4 | ASR 切换契约 | 是 | PASS | [EV-ASR-015](../evidence/asr/EV-ASR-015.md) |
| TEST-TTS-001 | P5 | Streaming | 是 | PASS | [EV-TTS-003](../evidence/tts/EV-TTS-003.md)（E4 目标机全链真引擎实播，#63 P5-V8，评审修复轮 2026-12-26 17:17 同冻结阈值重跑（P1-8 补 docs/21 必含列）；阈值 p95≤1.0 s 于跑分前 14:22:47 由 Proposed 冻结生效（DEC-P5-005 一次性窗口），跑后禁放宽；N=30 样本 p50=3.33 ms、p95=4.96 ms，`service_first_chunk_ms` p50=3.21/p95=4.85 ms、在线 RTF 均值 0.0092、服务 PSS 峰值 5,187 kB/RSS HWM 8,412 kB（112.08 s/1,120 条 /proc 采样），首包口径=客户端 speak→首个非空 audio 事件） |
| TEST-TTS-002 | P5 | Staging Buffer | 是 | PASS | [EV-TTS-005](../evidence/tts/EV-TTS-005.md)（E4 目标机真引擎实播，#64 P5-V9；DEC-P5-004 修订口径：快合成=自然速度单段+多段连发两形态，`peak_staged` 200/200/18 ≤200 帧（≤2.0 s）、`dropped=0` 三场景全硬线、播放欠载=0 仅对快合成设硬线；慢合成 0.5x 受控 pace 欠载 676 帧如实记录不设零判） |
| TEST-TTS-003 | P5 | Revision | 否 | PASS | [EV-TTS-010](../evidence/tts/EV-TTS-010.md)（E3 自动化：ctest `diis_tts_tests` 30 例全过 + 契约 `tts-conformance.ts` TEST-TTS-003 五例，判据记录见 `lifecycle/P5/03-TEST-REPORT.md`；证据记录已随 #68 落 `docs/13` 台账。口径细化：仅未发 audio 前允许替换） |
| TEST-TTS-004 | P5 | Submitted Frontier | 是 | PASS | [EV-TTS-006](../evidence/tts/EV-TTS-006.md)（E4 目标机真引擎实播，#64 P5-V9；harness native 接缝 ~5 ms 节奏连续采样 2,518 次（逐采样 JSONL 导出，非人工估算）：已消费≤已提交、两前沿单调不减、账本不越已 stage 边界，违例=0） |
| TEST-TTS-005 | P5 | Cancel | 否 | PASS | [EV-TTS-009](../evidence/tts/EV-TTS-009.md)（E3 自动化：ctest `diis_tts_tests` 39/39（P5-V3 新增取消与 `-15` 三态 9 例，注入停驻使交错确定）；契约 `tts-conformance.ts` 双路径三例（Mock 与真实 `diis-tts-ltvox-service` 子进程同一套断言：cancel resolve 后后续块=0 且后续 TtsEvent=0 并无 UNAVAILABLE、在途 revision 中止不误触发 CANCELLED、end() 排空已接受队列后才关闭事件流） + 真实侧五例（`-15` 三态各有确定终态：cancel 后 / cancel 前一刻 / 非 cancel；在途 revision 中止复用同一个 `-15` 却不进 CANCELLED；客户端非取消 `-15` 上报唯一 error、取消竞态零 error；cancel 回收独占子进程与 0700 临时目录；AbortSignal 与 cancel 同路径且重复触发不抛），判据记录见 `lifecycle/P5/03-TEST-REPORT.md`；证据记录已随 #68 落 `docs/13` 台账。判据收紧 DEC-P5-005：cancel 后零 TtsEvent 与 -15 映射） |
| TEST-TTS-006 | P5 | Audio Format | 是 | PASS | [EV-TTS-004](../evidence/tts/EV-TTS-004.md)（E4 真引擎 24k/48k 各一例协商+服务出口重采样+harness 实播，#63 P5-V8；时长误差两路 0.0000%≤1%；无变速由引擎确定性探针（sha256 逐字节一致）、包络相关 0.9994/1.0 与参考 ASR 三路一致证明；无杂音客观代理全绿，主观听感受用户音量 ~5% 限制留人工复核位） |
| TEST-TTS-007 | P5 | TTS 切换 | 是 | PASS | [EV-TTS-007](../evidence/tts/EV-TTS-007.md)（E4 目标机，#65 P5-V10，评审修复轮 P0-1 重跑 2026-12-26 17:19；Q18 口径：两个独立 OS 进程 LtVox session（ltvox-01/ltvox-02）段边界切换，按 `pw_stream` 逐帧**设备写出时刻**账本（`wts_ns` 写出墙钟+写游标区间）判新旧代写出时间窗交集重叠样本=0、逐行新代首写出后旧代写出样本=0（基线/切换中 cancel/切换中 kill -9 三轮均 0，86 项机器检查全真），旧代切换后零输出（`submitted=账本+discarded` 恒等 + 写出游标稠密核对，被丢弃帧不占设备位置），不使用 `explicit_stop`；无孤儿进程/临时目录零残留；段边界无双重发声听测留人工复核位，机器判定以写出时刻账本为准；旧口径证据保留于 raw/superseded-20261226/） |
| TEST-BRG-001 | P6 | Pure Echo | 是 | PLANNED | [EV-BRG-001](../evidence/p6/EV-BRG-001.md)（骨架；Phase A 驱动/冻结已备，未测）；另见 [EV-BRG-SIM-002](../evidence/p6/EV-BRG-SIM-002.md)（E3 软件仿真，非 E4） |
| TEST-BRG-002 | P6 | Near-end Speech | 是 | PLANNED | [EV-BRG-002](../evidence/p6/EV-BRG-002.md)（骨架；Phase A 驱动/冻结已备，未测）；另见 [EV-BRG-SIM-002](../evidence/p6/EV-BRG-SIM-002.md)（E3 软件仿真，非 E4） |
| TEST-BRG-003 | P6 | AEC Unavailable | 是 | BLOCKED | 另见 [EV-BRG-SIM-001](../evidence/p6/EV-BRG-SIM-001.md)（E3 软件仿真，非 E4） |
| TEST-BRG-004 | P6 | Reference Gap | 否 | PASS | [EV-BRG-004](../evidence/p6/EV-BRG-004.md)（E3，CI；`diis_aec_tests`/`diis_barge_in_tests`/`diis_aec_reference_tests`） |
| TEST-BRG-005 | P6 | Near-end Unknown | 否 | PASS | [EV-BRG-005](../evidence/p6/EV-BRG-005.md)（E3，CI；`diis_aec_tests`/`diis_barge_in_tests`） |
| TEST-BRG-006 | P6 | Reverse Generation Mismatch | 否 | PASS | [EV-BRG-006](../evidence/p6/EV-BRG-006.md)（E3，CI；`diis_aec_tests`/`diis_barge_in_tests`/`diis_aec_reference_tests`） |
| TEST-BRG-007 | P6 | Stop Accepted | 是 | BLOCKED | 另见 [EV-BRG-SIM-001](../evidence/p6/EV-BRG-SIM-001.md)（E3 软件仿真，非 E4） |
| TEST-BRG-008 | P6 | Physical Silence | 是 | BLOCKED | 另见 [EV-BRG-SIM-001](../evidence/p6/EV-BRG-SIM-001.md)（E3 软件仿真，非 E4） |
| TEST-BRG-009 | P6 | False Interruption Rate | 是 | PLANNED | [EV-BRG-009](../evidence/p6/EV-BRG-009.md)（骨架；Phase A 驱动/冻结已备，未测；统计报告项）；另见 [EV-BRG-SIM-002](../evidence/p6/EV-BRG-SIM-002.md)（E3 软件仿真 009 报告完整：7200.609 s、1739 次误打断=869.43 次/小时、123 完整干扰循环，非 E4） |
| TEST-BRG-010 | P6 | Missed Interruption Rate | 是 | PLANNED | [EV-BRG-010](../evidence/p6/EV-BRG-010.md)（骨架；Phase A 驱动/冻结已备，未测；统计报告项）；另见 [EV-BRG-SIM-002](../evidence/p6/EV-BRG-SIM-002.md)（E3 软件仿真，非 E4） |
| TEST-DLV-001 | P7 | Heard | 是 | PLANNED | — |
| TEST-DLV-002 | P7 | Uncertain | 是 | PLANNED | — |
| TEST-DLV-003 | P7 | Unheard | 否 | PLANNED | — |
| TEST-DLV-004 | P7 | Exactly Once | 否 | PLANNED | — |
| TEST-DLV-005 | P7 | Partial Playback | 是 | PLANNED | — |
| TEST-DLV-006 | P7 | Old Playback Settlement | 否 | PLANNED | — |
| TEST-LIVE-001 | P9 | Connect | 是 | PLANNED | — |
| TEST-LIVE-002 | P9 | Disconnect | 是 | PLANNED | — |
| TEST-LIVE-003 | P9 | Resume | 是 | PLANNED | — |
| TEST-LIVE-004 | P9 | Audio Input | 是 | PLANNED | — |
| TEST-LIVE-005 | P9 | Audio Output | 是 | PLANNED | — |
| TEST-LIVE-006 | P9 | Transcript | 是 | PLANNED | — |
| TEST-LIVE-007 | P9 | Tool Calling | 是 | PLANNED | — |
| TEST-LIVE-008 | P9 | Interruption | 是 | PLANNED | — |
| TEST-LIVE-009 | P9 | Fallback | 是 | PLANNED | — |
| TEST-SW-001 | P10 | ASR A→B | 是 | PLANNED | — |
| TEST-SW-002 | P10 | TTS A→B | 是 | PLANNED | — |
| TEST-SW-003 | P10 | LLM A→B | 否 | PLANNED | — |
| TEST-SW-004 | P10 | Realtime A→B | 否 | PLANNED | — |
| TEST-SW-005 | P10 | Context Migration | 否 | PLANNED | — |
| TEST-SW-006 | P10 | Session Boundary | 否 | PLANNED | — |
| TEST-SW-007 | P10 | Late Events | 否 | PLANNED | — |
| TEST-SW-008 | P10 | Rollback | 否 | PLANNED | — |
| TEST-AGT-001 | P11 | Background Task | 否 | PLANNED | — |
| TEST-AGT-002 | P11 | Progress | 否 | PLANNED | — |
| TEST-AGT-003 | P11 | Information | 否 | PLANNED | — |
| TEST-AGT-004 | P11 | Terminal | 否 | PLANNED | — |
| TEST-AGT-005 | P11 | Idempotency | 否 | PLANNED | — |
| TEST-AGT-006 | P11 | Old Epoch | 否 | PLANNED | — |
| TEST-AGT-007 | P11 | Permission | 是 | PLANNED | — |
| TEST-AGT-008 | P11 | Approval | 是 | PLANNED | — |
| TEST-AGT-009 | P11 | Cancel 与 Timeout | 是 | PLANNED | — |
| TEST-RES-001 | P12 | 350 MB Runtime | 是 | PLANNED | — |
| TEST-RES-002 | P12 | RSS/PSS 采样 | 是 | PLANNED | — |
| TEST-RES-003 | P12 | 30 分钟 Soak | 是 | PLANNED | — |
| TEST-RES-004 | P12 | 60 分钟 Soak | 是 | PLANNED | — |
| TEST-RES-005 | P12 | Queue Flood | 是 | PLANNED | — |
| TEST-RES-006 | P12 | Reconnection | 是 | PLANNED | — |
| TEST-RES-007 | P12 | Failure Recovery | 是 | PLANNED | — |
| TEST-SEC-001 | P11 | 密钥不泄漏 | 否 | PLANNED | — |
| TEST-SEC-002 | P11 | 默认不上传 | 是 | PLANNED | — |
| TEST-SEC-003 | P11 | IPC 权限 | 是 | PLANNED | — |
| TEST-SEC-004 | P11 | 注入防护 | 是 | PLANNED | — |
