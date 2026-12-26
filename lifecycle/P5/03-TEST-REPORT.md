# P5 TTS Provider — Test Report

> 文档版本 0.3.1 ｜ 状态：In Review（待 P5 独立门禁签字，见 [05-PHASE-ACCEPTANCE.md](05-PHASE-ACCEPTANCE.md)） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [E3/E4 分道表](#e3e4-分道表) · [自动化测试](#自动化测试) · [设备测试](#设备测试) · [结果](#结果)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P5 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | P5 实施工单代理（工单逐条记录） |
| 关联任务 | P5.1; P5.2; P5.3; P5.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-TTS-001, TEST-TTS-002, TEST-TTS-003, TEST-TTS-004, TEST-TTS-005, TEST-TTS-006, TEST-TTS-007 |
| 相关 Commit | P5-V1..V12 集成分支合并链 `3955877`（V1 #56）..`fdca642`（V12 定稿 #67）；评审修复 A `f33ff45`、B `ec26ddb`；E4 跑分 `a5502a6`（V8 #63）、V9/V10 证据提交（#64/#65）；#68 全量回归基线 `fdca642` |

## E3/E4 分道表

| Test ID | 判据等级 | 执行环境 | Evidence ID | 人工复核位 |
|---|---|---|---|---|
| TEST-TTS-001 | E4（目标机全链真引擎实播） | 目标机 PipeWire 默认 Sink | [EV-TTS-003](../../evidence/tts/EV-TTS-003.md) | 无 |
| TEST-TTS-002 | E4 | 目标机 | [EV-TTS-005](../../evidence/tts/EV-TTS-005.md) | 无 |
| TEST-TTS-003 | E3（CI/开发机自动化，`设备测试要求` 不要求） | ctest + 契约（Mock/真实双路径） | [EV-TTS-010](../../evidence/tts/EV-TTS-010.md) | 无 |
| TEST-TTS-004 | E4 | 目标机 | [EV-TTS-006](../../evidence/tts/EV-TTS-006.md) | 无 |
| TEST-TTS-005 | E3（CI/开发机自动化） | ctest + 契约（Mock/真实双路径） | [EV-TTS-009](../../evidence/tts/EV-TTS-009.md) | 无 |
| TEST-TTS-006 | E4 | 目标机 | [EV-TTS-004](../../evidence/tts/EV-TTS-004.md) | 主观听感留人工复核（`#67` 规程） |
| TEST-TTS-007 | E4 | 目标机双 OS 进程 | [EV-TTS-007](../../evidence/tts/EV-TTS-007.md) | 段边界无双重发声听测留人工复核 |

非判据证据（与上表分道，不互相冒充）：[EV-TTS-001](../../evidence/tts/EV-TTS-001.md)/[EV-TTS-002](../../evidence/tts/EV-TTS-002.md)（目标机自测，非 TEST ID）、[EV-TTS-008](../../evidence/tts/EV-TTS-008.md)（人工盲听口径，非 TEST ID）、离线评估链（`P5-V11-EVAL-REPORT.md`/`P5-V12-QUALITY-REPORT.md`，`rtf_mode=offline`）。

## 自动化测试

沙箱 E3 命令：

```bash
npm run test:native:model-services   # C++ 会话/服务测试（ctest 全量）
npm run test:contract                # Mock + 真实 diis-tts-ltvox-service 同一套断言
npm run check                        # typecheck + unit + python + docs/schema
```

当前结果（#68 P5-V13 于 `fdca642`（含评审修复 A/B 全部增量）全量回归复跑，2026-12-26）：`npm run check` **TOTAL_FAIL 0**（lint/lint:python/typecheck/unit/python/validate:docs 全绿；unit **15 pass / 0 fail**，含评审修复 A 新增 `tests/unit/tts-config-paths.test.ts`；python 单测全过 2 skip）；`npm run test:native` **9/9**、`test:native:pipewire` **9/9**、`test:native:model-services` **12/12**（32.97 s），其中 `diis_tts_tests` **46 例 0 失败**；`npm run test:contract` **126 tests：120 pass / 6 skipped / 0 fail**（6 skip 为目标机 opt-in 真引擎/播放，未设 `DIIS_LTVOX_TTS_TEST=1` 等开关按设计 SKIP）；`npm run demo:tts` **OK（E3）**：真子进程单段流式 10 块（9×1920 B + 320 B 尾块）经 UDS+memfd 播完、`segment_done` 唯一、子进程回收与临时目录清理断言通过；目标机 opt-in 一致性冒烟结果见「设备测试」节末《证据构建基线一致性》段。首次复跑口径历史（P5-V3/V4 逐例点名，保留备查）：`diis_tts_tests` **44 例 0 失败**（P5-V2 段队列/revision 之外，P5-V3 新增取消与 `-15` 三态 9 例：`cancel_during_synthesis_classifies_minus15_as_cancellation`、`sink_fault_before_cancel_keeps_failed_terminal_unique`、`non_cancel_sink_fault_maps_to_unavailable_and_stops_the_queue`、`revision_abort_surfaces_minus15_without_cancelling_the_session`、`cancel_is_idempotent_and_rejects_re_submission`、`close_is_idempotent_from_every_non_generating_state`、`end_drains_the_queue_then_emits_exactly_one_ended`、`end_on_drained_session_closes_the_stream_once`、`sink_hold_window_pins_inflight_revision_abort`；P5-V4 新增超时/负码 5 例：`runtime_negative_code_mapping_per_code`、`first_chunk_watchdog_timeout_is_single_failed_terminal`、`inter_chunk_watchdog_stays_reset_while_callbacks_keep_arriving`、`tail_block_wait_is_covered_by_the_same_watchdog`、`watchdog_abort_uses_the_fence_like_cancel`，并把 `error_code_mapping_table` 扩为 -1..-15 逐码全表）；contract TS 全量 **115 pass / 6 skipped / 0 fail**（6 skipped 为目标机 opt-in 真引擎与播放测试，未设 `DIIS_LTVOX_TTS_TEST=1` 等开关时按设计 SKIP；P5-V3 新增 11 例：TEST-TTS-005 双路径三例（cancel resolve 后零块零事件、revision 中止不误触发 CANCELLED、end 排空后才关流）、真实侧四例（`-15` 三态各有确定终态、在途 revision 中止复用 `-15` 不进 CANCELLED、客户端 error 竞态、AbortSignal 与 cancel 同路径）；P5-V4 新增 6 例（首包/块间看门狗超时唯一 TIMEOUT 终态与零后续、回调持续到达不触发计时断言、客户端 TIMEOUT 关流、运行期 `-14` 映射与脱敏日志、`--crash-after-chunks`/外部 `kill -9` 崩溃终态无 zombie 且新 `open()` 起新进程），均为 E3 沙箱行为断言补充，不挂 `TEST-TTS-*` 名义、不产任何延迟数字进验收矩阵）；unit **10 pass**；python 单测 40 例通过（2 skip）；`scripts/validate.py` **TOTAL_FAIL 0**。

## 设备测试

首包与格式 E4 已执行（P5-V8 #63，一键脚本 `scripts/acceptance/tts-e4-001.sh` / `tts-e4-006.sh`，串行纪律与 Profile V 治理记录随证据落盘）：`TEST-TTS-001` **PASS**（N=30，`first_audio_ms` p50=3.3 ms、p95=5.22 ms，阈值 p95≤1.0 s 跑分前冻结生效，见 DEC-P5-007 与 `evidence/tts/raw/p5-v8-e4/threshold-freeze.json`；评审修复轮 P1-8 于 2026-12-26 17:17 同冻结阈值重跑，现行数字 p50=3.33/p95=4.96 ms 并补齐 docs/21 表 2 必含列，原轮数据保留 `raw/superseded-20261226/`），`TEST-TTS-006` **PASS**（24k/48k 时长误差均 0.0000%，无变速旁证齐，主观听感留人工复核位），证据为 [EV-TTS-003](../../evidence/tts/EV-TTS-003.md) / [EV-TTS-004](../../evidence/tts/EV-TTS-004.md)。缓冲与播放前沿 E4 已执行（P5-V9 #64，一键脚本 `scripts/acceptance/tts-e4-002.sh` / `tts-e4-004.sh`，同一 preflight/Profile V 治理库与 harness native 统计接缝）：`TEST-TTS-002` **PASS**（快合成两场景 `peak_staged=200`、`dropped=0`、欠载=0 硬线；慢合成 0.5x 受控 pace 下 `peak_staged=18`、`dropped=0`、欠载 676 帧按 DEC-P5-004 如实记录不设零判），`TEST-TTS-004` **PASS**（连续采样 2,518 次 @~5.1 ms，已消费≤已提交、两前沿单调不减、账本不越已 stage 边界，违例=0），证据为 [EV-TTS-005](../../evidence/tts/EV-TTS-005.md) / [EV-TTS-006](../../evidence/tts/EV-TTS-006.md)。双实例段边界切换 E4 已执行（P5-V10 #65，一键脚本 `scripts/acceptance/tts-e4-007.sh`，同一 preflight/Profile V 治理库与 harness 逐帧账本）：`TEST-TTS-007` **PASS**（Q18 口径：ltvox-01/ltvox-02 两独立 OS 进程 session 汇入单条 `pw_stream`，段边界 generation 切换；基线/切换中 `cancel()`/切换中 `kill -9` 三轮按 P0-1 修正的**设备写出时刻**账本判新旧代写出墙钟窗口重叠样本均 =0（重跑 2026-12-26 17:19，86 项机器检查全真，原口径数据保留 `raw/superseded-20261226/`）、旧代零输出三重核对（序位/恒等/游标稠密）、零孤儿进程与临时目录零残留、事件流终态唯一引用 V3 语义复测；无双重发声听测留人工复核位），证据为 [EV-TTS-007](../../evidence/tts/EV-TTS-007.md)。`TEST-TTS-003/005` 按 `docs/11` 判据为 E3 自动化（`设备测试要求 不要求`），不依赖 E4 记录即可判定，证据分别为 [EV-TTS-010](../../evidence/tts/EV-TTS-010.md)/[EV-TTS-009](../../evidence/tts/EV-TTS-009.md)；人工盲听 MOS 与 OQ-12 TTS 侧结论已由 #67 收口（[EV-TTS-008](../../evidence/tts/EV-TTS-008.md)，人工口径，非 TEST-TTS 判据）。

**证据构建基线一致性（#68 记录）**：E4 正式跑分（001/002/004/006/007）的构建基线为评审修复分支 `97b0a18`（V10 #65 合并）..`39861ad`（V4 #59 合并）区间的 fix-b 构建——评审修复 A（`f33ff45`）为服务端计数器/参数校验/客户端路径解析类增量，修复 B（`ec26ddb`）为 E4 工具链与写出时钟记账（001/007 已在该轮内以修正口径重跑，见 DEC-P5-008）；两者均不改变会话时序与播放语义。#68 于合并后 tip `fdca642` 复跑目标机一致性冒烟（2026-12-26，行为断言补充，不重开判据、不改写既有证据文件）：`npm run test:ltvox:target` **3/3 pass**（capabilities 如实声明 / 三声线各一段真引擎合成 / 模型缺失与坏 magic 拒启，构建 `DIIS_BUILD_LTVOX_TTS=ON` 全绿）；`npm run test:tts:playback:target` **verdict PASS**（五场景 nullsink/paced/burst/switch/stop 全断言过、`frontier_violations=0`、`discarded_stale_frames=0`、`emitted_after_stop=194` 如实记录、自测残留节点 0；本次冒烟输出留在会话临时目录，未覆盖 `evidence/tts/raw/p5-v7-playback/` 已入库证据）。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-TTS-001 | PASS | [EV-TTS-003](../../evidence/tts/EV-TTS-003.md) | E4（P5-V8 #63，目标机全链：真 LtVox + 真实 `src/tts/` 客户端逐段 speak + 事件流→harness 物理默认 Sink 实播）；N=30（frozen corpus `base` 全量，P8 标准用法 `segment_id`+`revision:1`+`final:true`），`first_audio_ms` p50=3.33 ms、p95=4.96 ms（min 2.25/max 6.36）≤ 冻结阈值 1.0 s；30/30 `segment_done`、零 error、环/播放 dropped=0、underrun=0、前沿违例 0；写出账本样本恒等 submitted=output=5,395,200；docs/21 表 2 补齐列（P1-8）：`service_first_chunk_ms` p50=3.21/p95=4.85 ms、在线 RTF 均值 0.0092/p95 0.0096、服务 PSS 峰值 5,187 kB、RSS HWM 8,412 kB（/proc 100 ms 周期 112.08 s/1,120 条）；口径：speak→首个非空 audio 事件、测量时引擎空闲起步、转发经内存队列与 1× 播放节奏解耦；修复轮重跑 2026-12-26 17:17，原轮保留 `raw/superseded-20261226/` |
| TEST-TTS-002 | PASS | [EV-TTS-005](../../evidence/tts/EV-TTS-005.md) | E4（P5-V9 #64，目标机真引擎+harness 物理默认 Sink 实播）；DEC-P5-004 修订口径：快合成（自然速度单段 564 帧、多段连发 4 段 945 帧）`peak_staged_frames=200` ≤200（2.0 s 逻辑水位）、`ring_dropped=0`、播放期 `underrun_frames=0` 硬线成立（门控重试 168/336 次帧零丢失）；慢合成（0.5x 受控 pace，供应/时长比 2.00 机器复核）`peak_staged=18`、`dropped=0`，欠载 676 个 10 ms 单位如实记录、不设零判；全段 `segment_done` 零 error、exit `eof` 正常排空 |
| TEST-TTS-003 | PASS | [EV-TTS-010](../../evidence/tts/EV-TTS-010.md) | ctest `diis_tts_tests` 30/30（`queued_revision_replacement_zeroes_old_snapshot_commits`、`in_flight_revision_replacement_aborts_old_attempt_with_zero_commits`、`revision_window_rejects_same_backwards_and_after_audio`、`replacement_of_a_finished_zero_audio_attempt_requeues_the_snapshot`、`latest_revision_final_flag_decides_the_terminal`、`end_closes_submit_window_and_is_idempotent`）+ 契约 `tests/contract/tts-conformance.ts` TEST-TTS-003 五例（Mock 与真实服务同一套断言）+ `tests/contract/tts-real-service.test.ts` 真实裸控制面满环停写下 revision 窗口与 stats 计数；判据满足：未提交窗口内旧 revision 提交数=0、已发 audio 后改 revision 拒绝且原 segment 不受影响、同号/倒退 revision 拒绝、`end()` 关闭提交窗幂等。证据记录与 `docs/13` 台账行已随 #68 P5-V13 门禁收尾落盘（[EV-TTS-010](../../evidence/tts/EV-TTS-010.md)，E3 级，不冒充 E4 判据数字） |
| TEST-TTS-004 | PASS | [EV-TTS-006](../../evidence/tts/EV-TTS-006.md) | E4（P5-V9 #64，目标机真引擎实播）；播放全程 12.8 s 由 harness native `FrontierMonitor` 接缝以 ~5 ms 节奏连续采样 (submitted, consumed) 2,518 次并逐采样导出 JSONL（行数与原生计数精确相等，非人工估算）：已消费≤已提交、两前沿单调不减、逐帧输出账本 1,502 行首尾相接且末行 end_sample 不越已 stage 边界（720,600=终值前沿），native 计数与逐行独立复核违例均=0；`ring_dropped=0`、播放期 `underrun=0`、零 error |
| TEST-TTS-005 | PASS | [EV-TTS-009](../../evidence/tts/EV-TTS-009.md) | ctest `diis_tts_tests` 39/39（P5-V3 新增取消与 `-15` 三态 9 例，注入停驻使交错确定）；契约 `tts-conformance.ts` 双路径三例（Mock 与真实 `diis-tts-ltvox-service` 子进程同一套断言：cancel resolve 后后续块=0 且后续 TtsEvent=0 并无 UNAVAILABLE、在途 revision 中止不误触发 CANCELLED、end() 排空已接受队列后才关闭事件流） + 真实侧五例（`-15` 三态各有确定终态：cancel 后 / cancel 前一刻 / 非 cancel；在途 revision 中止复用同一个 `-15` 却不进 CANCELLED；客户端非取消 `-15` 上报唯一 error、取消竞态零 error；cancel 回收独占子进程与 0700 临时目录；AbortSignal 与 cancel 同路径且重复触发不抛）；判据记录见 [EV-TTS-009](../../evidence/tts/EV-TTS-009.md)（#68 随台账登记，E3 级，不冒充 E4 判据数字）；环境 CI/开发机；`设备测试要求` 不要求；正常取消的 `-15` 恒不映射 UNAVAILABLE，非取消 `-15` 恒为唯一 `error{UNAVAILABLE, retryable:true}`（DEC-P5-005） |
| TEST-TTS-006 | PASS | [EV-TTS-004](../../evidence/tts/EV-TTS-004.md) | E4（P5-V8 #63）；24k/48k 各一例协商（每事件格式断言违例 0）+ 服务出口重采样 + harness `--rate` 匹配实播；vs 同文本 16k 基准时长误差 0.0000%/0.0000%（≤1%，`ceil(N16·L/M)` 公式精确命中；引擎确定性探针 sha256 逐字节一致排除跨次抖动）；无变速：包络相关 0.9994/1.0、回采时长比 1.0、参考 ASR 三路转写一致（CER 0.0357 仅可懂度旁证）；无杂音：clipped=0、最长静音 ≤3.7 ms、播放 dropped/underrun=0，主观听感因用户音量 ~5% 只读受限留人工复核位（`#67` 规程） |
| TEST-TTS-007 | PASS | [EV-TTS-007](../../evidence/tts/EV-TTS-007.md) | E4（P5-V10 #65，目标机双独立 OS 进程真引擎实播，Q18 口径）；两 LtVox session（`ltvox-01`/`ltvox-02`，各自独占 `diis-tts-ltvox-service` 进程：双 PID 切换瞬间均存活、0700 scratch 目录互异、ring memfd inode 互异、RSS 8.4–8.6 MB/进程，pgrep 确认 open() 各起新进程）汇入单条 `pw_stream`，A 播放中提交 B 段并以 `playback_generation+1` 段边界切换（不使用 `explicit_stop`：`stop_accepted=false`、`invalid_submits=0`、B 接续 306 帧播完）；`pw_stream` 逐帧**设备写出时刻**账本（P0-1 修正口径，重跑 2026-12-26 17:19：cancel/kill9 轮 718 行=gen1 412+gen2 306、natural 轮 692 行=386+306）按新旧代写出墙钟窗口求交**重叠样本=0** 且逐行新代首写出后旧代写出样本=0（基线/切换中 `cancel()`/切换中 `kill -9` 三轮均 0，86 项机器检查全真；gen1→gen2 写出间隔 256.03 ms/82.7 µs/281.8 µs）；旧代切换后零输出：首个 gen-2 行后 gen-1 行=0、写出游标稠密（被丢弃帧不占设备位置）、`submitted=账本+discarded` 恒等（892=692+200、898=718+180、898=718+180）；切换释放的 621–622 个迟到旧代块在块缝整体拒绝；`ring_dropped=0`、`peak_staged=200`、前沿违例 0、切换间隙欠载 244–272 帧（按轮）如实记录（先断旧再起新，写出墙钟实测无交叠）；原口径轮数据保留 `raw/superseded-20261226/p5-v10-e4/`；注入下两 PID 回收、0700 临时目录零残留、零孤儿进程，事件流终态唯一（cancel 后零事件零 error；kill 后恰一 `UNAVAILABLE`，引用 #58 V3 语义）；无双重发声听测受用户音量 ~5% 限制留人工复核位；Profile V 路由一致、残留 0；E3/Fake 零混入 |
