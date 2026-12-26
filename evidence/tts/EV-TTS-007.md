# EV-TTS-007 TEST-TTS-007 双实例段边界切换 E4 正式跑分（目标机，双 OS 进程真引擎实播）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [操作步骤](#操作步骤) · [原始结果](#原始结果) · [结论](#结论)

## 范围

工单 #65（P5-V10）`TEST-TTS-007`（E4，目标设备，Q18 双独立实例口径）正式跑分记录：两个独立 OS 进程的 LtVox session——A（声线 `ltvox-01`）与 B（声线 `ltvox-02`，`TtsServiceProvider` 每 `open()` 独占一个 `diis-tts-ltvox-service` 子进程，docs/20 §进程与拓扑 / RK-13 结构隔离）——经真实 `src/tts/` 客户端把事件流 PCM 汇入同一个 `diis_tts_playback_harness`（单条 `pw_stream` 物理默认 Sink 输出）：A 播放中提交 B 段，B 首个音频块携带递增 `playback_generation=2`，在段边界完成切换。判定（`issue-55` §007 重叠样本度量 / §E4 播放链路）：

- **重叠样本 = 0**：以 harness 逐帧 `pw_stream` 输出账本（帧 `gen`/`seq`/起止样本区间/时间戳）对旧代（gen-1）与新代（gen-2）输出区间逐对求样本交集求和，三轮均为 **0**；
- **旧 generation 帧零输出（计数核对）**：账本中首个 gen-2 行之后无任何 gen-1 行；提交帧数恒等式 `submitted_frames = 账本行数 + discarded_stale_frames` 与 `账本断口样本 = discarded_stale_frames × 480` 精确成立（旧代在架帧全部被 sink 丢弃、迟到块在块缝整体拒绝，无一到达设备或账本）；
- **切换不使用 `explicit_stop`**：`stop_accepted=false`、`invalid_submits=0`（控制器全程 `Running`，docs/20 §切换与在途取消的隔离）；
- **段边界听测**：重叠=0 的机器口径为账本区间核对；无双重发声的听测为主观项，本机用户音量约 5%（只读观测）留人工复核位（见下）。

不包含：TEST-TTS-002 缓冲判据、004 前沿判据（既有 [EV-TTS-005](EV-TTS-005.md)/[EV-TTS-006](EV-TTS-006.md)）、TEST-TTS-005 取消 E3 语义（#58 契约证据；本用例仅引用其终态唯一语义做客户端侧复测，不新增服务侧行为）、P10 双引擎实时切换（spec 明确本切片不含，007 按 Q18 用两个 LtVox 实例）。E3/Fake 数字零混入。

## 环境

与 [EV-TTS-006](EV-TTS-006.md) 同一目标机；本 worktree 内全 ON 构建 `build/native-ltvox`（MODEL_SERVICES+LTVOX_TTS+PIPEWIRE_BACKEND=ON，上游 pin `811d669b…` 复核一致）；测试文本取冻结评测集 `base` 子集（`corpus_sha256 f490f03b…d47d1a7c` 同清单）：A=`tts-base-001..012`（12 段连发，720 块 / 1,372,800 B ≈ 42.9 s 音频），B=`tts-base-013`（51 块 / 97,600 B ≈ 3.05 s）；`style 1`、epoch 2、16k/mono/s16le 协商。跑前串行/负载快照 loadavg 1.54/1.75/1.93（[raw/preflight-007.txt](raw/p5-v10-e4/preflight-007.txt)）、默认路由快照+trap 与治理同 #63/#64 纪律（[raw/route-before-007-wpctl.txt](raw/p5-v10-e4/route-before-007-wpctl.txt)）；目标 Sink `alsa_output.pci-0000_03_00.6.analog-stereo` 运行时查询。

## 操作步骤

一键复现：

```bash
scripts/acceptance/tts-e4-007.sh
```

三轮场景（每轮全新双 provider + 独立 harness 实例，串行执行）：

1. `natural-switch`——基线段边界切换；
2. `cancel-switch`——切换中（B 首块抵达后 ~0.03 ms）对旧 session `cancel()`；
3. `kill9-switch`——切换中对旧服务进程 `kill -9`。

driver 行为：A 段连发并以 1.5× 受控 pace 供往 harness（V9 TEST-TTS-002 pace 注入先例；引擎本身 >>1×，切换点 A 已交付客户端的 PCM 约 623 块仍在队列/管道/在架环中，即真实在途量）；首个非空 A 事件后 4.0 s 提交 B 段，B 块以 `generation=2` 优先插队转发（两个 session 是独立事件源，切换流到达即转发）→ harness 读到 B 首块时递增 `playback_generation`，切换后 A 迟到块整体拒绝（`stale_chunks`）、在架旧代帧 pop 即丢（`discarded_stale_frames`）。verdict 脚本 `tts-e4-007-stats.py` 对每轮账本做逐对区间求交（重叠样本）、旧代序位、断口=丢弃×480 恒等、提交=账本+丢弃恒等、水位/丢弃/前沿违例、事件流终态唯一、进程与临时目录泄漏共 **80 项机器检查**。

## 原始结果

判定汇总（[raw/EV-TTS-007-verdict.json](raw/p5-v10-e4/EV-TTS-007-verdict.json)：30+23+23+4=80 项 checks 全真；driver 明细 [raw/EV-TTS-007-driver.json](raw/p5-v10-e4/EV-TTS-007-driver.json)；三轮账本各自独立落盘：[ledger-natural.jsonl](raw/p5-v10-e4/ledger-natural.jsonl) sha256 `5c663b30…63cdce`、[ledger-cancel.jsonl](raw/p5-v10-e4/ledger-cancel.jsonl) `b3715c2a…b93537`、[ledger-kill9.jsonl](raw/p5-v10-e4/ledger-kill9.jsonl) `6c5823b6…f037ba`）：

| 指标 | 值（三轮各自独立测得，数值一致） |
|---|---|
| 新旧代输出区间重叠样本（逐对求交） | **0 / 0 / 0** |
| 切换点 | t≈4031–4035 ms（B 首块 gen=2 → `generation_bumps=1`） |
| 旧代在架帧被 sink 丢弃 | `discarded_stale_frames` = **180**（×480=86,400 样本断口，与账本断口精确相等） |
| 旧代迟到块块缝整体拒绝 | `stale_chunks` = **621**（切换释放的在途队列，全部拒收） |
| 旧代切换后零输出 | 首个 gen-2 账本行之后 gen-1 行数 = **0**；`submitted_frames 898 = 账本 718 + discarded 180` 恒等成立 |
| 账本 | 718 行 = gen-1 412 行（197,760 样本，≈4.12 s）+ gen-2 306 行（146,640 样本 ≈3.06 s，含 1 个 240 样本尾块）；游标单调、`ledger_overflow=0` |
| 切换未用显式停止 | `stop_accepted=false`、`invalid_submits=0`（控制器保持 `Running`，B 正常接续 306 帧播完，exit `eof` 排空） |
| 播放链纪律 | `peak_staged_frames=200`、`ring_dropped=0`、`frontier_violations=0`；段边界切换间隙期欠载 244 个 10 ms 单位如实记录（先断旧再起新，无重叠） |
| 听测边界 | gen-1→gen-2 提交时间戳间隔 ≈1.30 s（旧代截断→静音→新代起播，无双重发声来源） |

进程隔离证据（natural 轮捕获于切换瞬间，另两轮独立 PID 对全列于 driver JSON）：

| 项 | session A | session B |
|---|---|---|
| 服务 PID | 986192 | 986198 |
| 临时 socket 目录（basename） | `diis-tts-KeJKhR`（0700） | `diis-tts-0DWehl`（0700） |
| VmRSS | 8,608 kB | 8,528 kB |
| ring memfd（dev:inode） | `00:01:600959` | `00:01:606563` |

两 PID 均存活于切换瞬间、目录与 memfd inode 互不相同；`open()` 两 session 后 pgrep 新增服务进程数 = 2（每 session 独占 OS 进程，绝非同进程多实例）。对照上游限制（RK-13，docs/20 §进程与拓扑）：LtVox 上游引擎依赖进程内全局可变状态（如 `stream8.cpp:319/331` 的全局 `ch8_acoustic_us` 与 arena 工作区绑定、忽略 `request_id`），同进程多实例必然串音串状态——服务二进制符号表见 [raw/service-globals-007-nm.txt](raw/p5-v10-e4/service-globals-007-nm.txt)（`nm` 数据段符号，进程私有）；本验收的进程模型从结构上排除该冲突，以上为说明性断言而非判据。

取消/失败注入（各一轮，账本重叠仍=0）：

- `cancel-switch`：切换中 `sessionA.cancel()` → 旧代在架 180 帧仍全部丢弃、迟到 621 块仍全部拒收、`overlap=0`；A 事件流终态唯一（cancel resolve 后新事件 = 0、零 `error`，引用 V3 语义 #58 契约，不新增服务侧行为）；A 服务进程与 0700 临时目录随 cancel 回收。
- `kill9-switch`：切换中对 A 服务进程 `kill -9`（PID 986385 直接消失，无僵尸/孤儿）→ 切换语义不受影响：`overlap=0`、丢弃/拒绝计数与基线轮一致；A 客户端事件流收到恰好一个终态 `error {UNAVAILABLE, retryable:false}` 后流关闭、其后零事件（V3 语义）；B 进程不受波及（独立 OS 进程，51 块照常合成并播完 306 帧、零 error）。
- 泄漏断言（三轮全过）：每轮结束时两服务 PID 均不存在、两临时目录均不存在、pgrep 残留服务进程=0；整跑后 `final_orphan_service_pids=[]`；跑前后 `pgrep` 快照见 [raw/pids-before-007.txt](raw/p5-v10-e4/pids-before-007.txt)/[raw/pids-after-007.txt](raw/p5-v10-e4/pids-after-007.txt)（均无服务进程）。

- 治理：默认路由跑前后一致、自建播放节点残留 0（[raw/route-before-007-after.txt](raw/p5-v10-e4/route-before-007-after.txt)）；未触碰 Sink 60 持久配置/Source 61/null-sink 73；无 sudo；无 `/home` 硬编码（scratch 目录仅记录 basename）。
- 主观听感：用户音量约 5%（只读观测，未改写），段边界「无双重发声」听测复核**留人工位**——账本口径已证明新旧代设备输出区间交集为 0 且切换间隙为静音（欠载零填），人工可在同产物上复听确认；PCM/WAV 不入库，事件流与逐帧账本 JSONL 全量入库。

## 结论

`TEST-TTS-007`（E4）**PASS**：两个独占 OS 进程的 LtVox session（ltvox-01/ltvox-02）经真实客户端在段边界完成切换，三轮（基线/切换中 cancel/切换中 kill -9）以 `pw_stream` 逐帧账本判定的新旧输出区间**重叠样本均为 0**；旧 generation 切换后零输出（序位+计数+断口三重恒等核对）；进程隔离（双 PID、独立 0700 scratch、互异 ring memfd、各自 RSS）与取消/失败注入下的零孤儿进程、零临时目录残留、事件流终态唯一全部机器复核成立；听测主观项如实留人工复核位。矩阵与 `docs/11` 状态同步回填。
