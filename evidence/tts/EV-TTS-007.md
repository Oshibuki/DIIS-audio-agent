# EV-TTS-007 TEST-TTS-007 双实例段边界切换 E4 正式跑分（目标机，双 OS 进程真引擎实播）

> 文档版本 0.4.0 ｜ 状态：Draft ｜ 更新：2026-12-26（评审修复轮 P0-1：重叠度量改为设备写出时钟并重跑，原口径见「度量方法修订」） ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [度量方法修订](#度量方法修订p0-1) · [环境](#环境) · [操作步骤](#操作步骤) · [原始结果](#原始结果) · [结论](#结论)

## 范围

工单 #65（P5-V10）`TEST-TTS-007`（E4，目标设备，Q18 双独立实例口径）正式跑分记录（评审修复轮重跑）：两个独立 OS 进程的 LtVox session——A（声线 `ltvox-01`）与 B（声线 `ltvox-02`，`TtsServiceProvider` 每 `open()` 独占一个 `diis-tts-ltvox-service` 子进程，docs/20 §进程与拓扑 / RK-13 结构隔离）——经真实 `src/tts/` 客户端把事件流 PCM 汇入同一个 `diis_tts_playback_harness`（单条 `pw_stream` 物理默认 Sink 输出）：A 播放中提交 B 段，B 首个音频块携带递增 `playback_generation=2`，在段边界完成切换。判定（issue-55 §007 重叠样本度量 / docs/21 切换重叠样本数）：

- **重叠样本 = 0**：以 harness 逐帧 `pw_stream` **设备写出时刻**账本（帧 `gen`/`seq`/写出游标样本区间/写出墙钟 `wts_ns`/提交侧 `ts_ns`）计算新旧两代写出时间窗的交集（按 48 kHz 折算为样本数），三轮均为 **0**；同时逐行核对「新代首次写出之后旧代写出的样本数」= **0**；
- **旧 generation 帧零输出（计数核对）**：账本中首个 gen-2 行之后无任何 gen-1 行；提交帧数恒等式 `submitted_frames = 账本行数 + discarded_stale_frames` 三轮精确成立（旧代在架帧被 sink 丢弃、迟到块在块缝整体拒绝，无一到达设备或账本）；写出游标稠密无断口（被丢弃帧不占设备位置）；
- **切换不使用 `explicit_stop`**：`stop_accepted=false`、`invalid_submits=0`（控制器全程 `Running`，docs/20 §切换与在途取消的隔离）；
- **段边界听测**：重叠=0 的机器口径为写出时刻账本核对；无双重发声的听测为主观项，本机用户音量约 5%（只读观测）留人工复核位（见下）。

不包含：TEST-TTS-002 缓冲判据、004 前沿判据（既有 [EV-TTS-005](EV-TTS-005.md)/[EV-TTS-006](EV-TTS-006.md)）、TEST-TTS-005 取消 E3 语义（#58 契约证据；本用例仅引用其终态唯一语义做客户端侧复测，不新增服务侧行为）、P10 双引擎实时切换（spec 明确本切片不含，007 按 Q18 用两个 LtVox 实例）。E3/Fake 数字零混入。

## 度量方法修订（P0-1）

评审 P0-1 指出原口径为构造保证：旧账本行的样本区间取自提交侧 `sample_cursor_`（`ts_ns` 为提交时刻 `steady_clock`），游标单调且旧代帧 pop 即丢不产生行，新旧代区间**在数据结构上不可能相交**，`overlap_samples` 恒为 0，与设备实际写出时序无关。本轮修正（`native/audio-worker/core/playback_driver.{h,cpp}`、`pipewire_playback_sink.cpp`、`tts_playback_harness.cpp`、`tts-e4-007-stats.py`）：

- 账本改在 `on_process` 帧**写出完成时刻**记账：`PlaybackSinkCore::mark_written(frame, steady_ns)` 由 sink 在帧的最后一字节写入 `pw_stream` buffer 时调用，行为 `(generation, sequence, 写出游标 [start,end), wts_ns 写出墙钟, ts_ns 提交侧时间戳, bytes)`；被 pop 即丢弃的旧代帧不产生行、不占设备位置；跨 process cycle 的分片帧按 pop 时 `header.payload_bytes` 记完整长度（`diis_playback_driver_tests::write_clock_ledger_books_only_written_frames_verbatim` 固定该行为：时钟按调用方原样记录、可如实呈现交错写出）。
- 判定改为两代写出墙钟窗口的交集（`overlap_samples = [max(first₁,first₂), min(last₁,last₂)] ∩ × 48 kHz`）+ 逐行「新代首写出后旧代写出样本」双口径；窗口不再由游标构造排除，任何泄漏/交错写出都会使两口径 >0——判据可证伪。
- 本轮同时把 007 脚本族构建目录改用 `$DIIS_E4_BUILD` 变量（Standards 3.3）、`tts-e4-007-driver.ts` 的 kill -9 阶段清理入 `finally`（Standards §4.1，任一轮中途失败也不残留服务/harness 进程）。

**新旧口径对比（如实说明）**：本轮实测的 `gen1→gen2` 写出间隔为 natural **256.03 ms**、cancel **82.7 µs**、kill9 **281.8 µs**（旧代最后写出→新代首写出的设备墙钟差），而原轮以提交侧时间戳推算的间隔约 1.30 s——提交侧口径把「仍在 1× 播放的在架旧代音频」误计为已静默，写出时刻口径才是设备真实时序：natural 轮切换触发后内核管道内残余的旧代 PCM 继续以 1× 写出（gen=1 仍为当前代），harness 读到 B 块递增代际后旧代在架帧整批 pop 丢弃、设备短暂零填欠载（272 个 10 ms 单位含该窗口），B 首块随后写出。两轮**重叠样本均为 0** 的结论不变，但其含义由「区间构造无交」升级为「设备写出墙钟无交」。原轮数字与账本保留于 [raw/superseded-20261226/p5-v10-e4/](raw/superseded-20261226/p5-v10-e4/)（31 个文件逐字节保留，含旧格式账本三份），现行判据以本文件为准；旧「`discarded×480`=账本断口」恒等式在写出游标下不再成立（丢弃帧不占位），由「写出游标稠密（断口=0）+ `submitted=账本+discarded`」两条新恒等式取代（`ledger_dense_write_cursor`、`discarded_count_matches_ledger`，均入 verdict checks）。

## 环境

与 [EV-TTS-003](EV-TTS-003.md) 同一目标机（node v24.18.0 / PipeWire 1.6.4 / WirePlumber 0.5.14，物理默认 Sink `alsa_output.pci-0000_03_00.6.analog-stereo` 运行时查询）；本 worktree 全 ON 构建 `build/native-ltvox`（MODEL_SERVICES+LTVOX_TTS+PIPEWIRE_BACKEND=ON，上游 pin `811d669b…` preflight 复核一致；LtVox 树经 `LTVOX_UPSTREAM_DIR`/`LTVOX_MODEL_DIR` 环境变量解析——P1-7 可移植口径，无工作区专有 glob）；测试文本取冻结评测集 `base` 子集（`corpus_sha256 f490f03b…d47d1a7c` 同清单）：A=`tts-base-001..012`（12 段连发，720 块 / 1,372,800 B ≈ 42.9 s 音频），B=`tts-base-013`（51 块 / 97,600 B ≈ 3.05 s）；`style 1`、epoch 2、16k/mono/s16le 协商（harness→设备 48k 立体声）。跑前串行/负载快照（[raw/preflight-007.txt](raw/p5-v10-e4/preflight-007.txt)，本轮 17:19 现场）、默认路由快照+trap 与治理同 #63/#64 纪律（[raw/route-before-007-wpctl.txt](raw/p5-v10-e4/route-before-007-wpctl.txt)）；不触碰 Sink 60 持久配置、Source 61、null-sink 73，无 sudo。

## 操作步骤

一键复现（wrapper 已经 `e4_run_driver` 收拢统一 driver 调用/tee/DRIVER_RC/stats，Standards 2.2）：

```bash
export LTVOX_UPSTREAM_DIR=/path/to/ltvox-esp32c3 LTVOX_MODEL_DIR=$LTVOX_UPSTREAM_DIR/models
scripts/acceptance/tts-e4-007.sh
```

三轮场景（每轮全新双 provider + 独立 harness 实例，串行执行，任一轮中途异常亦经 driver `finally` 清理）：

1. `natural-switch`——基线段边界切换；
2. `cancel-switch`——切换中（B 首块抵达后 ~0.03 ms）对旧 session `cancel()`；
3. `kill9-switch`——切换中对旧服务进程 `kill -9`。

driver 行为：A 段连发并以 1.5× 受控 pace 供往 harness（V9 TEST-TTS-002 pace 注入先例；引擎本身 >>1×，切换点 A 已交付客户端的 PCM 623–624 块仍在队列/管道/在架环中，即真实在途量 1,372,800 B）；首个非空 A 事件后 4.0 s 提交 B 段，B 块以 `generation=2` 优先插队转发（两个 session 是独立事件源，切换流到达即转发）→ harness 读到 B 首块时递增 `playback_generation`，切换后 A 迟到块整体拒绝（`stale_chunks`）、在架旧代帧 pop 即丢（`discarded_stale_frames`）且不再写出。verdict 脚本 `tts-e4-007-stats.py` 对每轮写出时刻账本做新旧代写出墙钟窗口求交（重叠样本）+ 逐行 stale-written 核对、旧代序位、写出游标稠密/`submitted=账本+discarded` 恒等、水位/丢弃/前沿违例、事件终态与隔离/泄漏断言。

## 原始结果

判定汇总（[raw/EV-TTS-007-verdict.json](raw/p5-v10-e4/EV-TTS-007-verdict.json)：32+25+25+4=86 项 checks 全真；driver 明细 [raw/EV-TTS-007-driver.json](raw/p5-v10-e4/EV-TTS-007-driver.json)；三轮写出账本各自独立落盘：[ledger-natural.jsonl](raw/p5-v10-e4/ledger-natural.jsonl) sha256 `9315c465…970737`、[ledger-cancel.jsonl](raw/p5-v10-e4/ledger-cancel.jsonl) `9d607e2d…f4189e`、[ledger-kill9.jsonl](raw/p5-v10-e4/ledger-kill9.jsonl) `6d1cf26a…0a2c5d`；跑分开始 `2026-12-26T17:19:30+08:00`）：

| 指标 | natural | cancel | kill9 |
|---|---|---|---|
| 新旧代写出墙钟窗口交集（48k 折算样本） | **0** | **0** | **0** |
| 新代首写出后旧代写出样本（逐行） | **0** | **0** | **0** |
| gen1→gen2 写出间隔 | 256,029,826 ns | 82,673 ns | 281,752 ns |
| 切换点 | t=4038.86 ms | t=4035.89 ms | t=4037.40 ms |
| `generation_bumps` | 1 | 1 | 1 |
| 旧代在架帧被 sink 丢弃（=期望） | **200**（=200） | **180**（=180） | **180**（=180） |
| 旧代迟到块块缝整体拒绝 | **622** | **621** | **621** |
| 恒等 `submitted=账本+discarded` | 892=692+200 ✓ | 898=718+180 ✓ | 898=718+180 ✓ |
| 账本 | 692 行 = gen1 **386** + gen2 306 | 718 行 = gen1 **412** + gen2 306 | 718 行 = gen1 **412** + gen2 306 |
| gen2 写出样本（B 完整播完） | 146,640（≈3.055 s） | 146,640 | 146,640 |
| 写出游标 | 稠密（断口=0，游标单调） | 同左 | 同左 |
| 切换未用显式停止 | `stop_accepted=false`、`invalid_submits=0` | 同左 | 同左 |
| 播放链纪律 | `peak_staged_frames=200`、`ring_dropped=0`、`frontier_violations=0`、`ledger_overflow=0`、exit `eof` | 同左 | 同左 |
| 欠载（10 ms 零填单位，如实记录） | 272 | 244 | 244 |

三轮 `overlap_samples=0` 且逐行 stale-written=0：切换后代际过滤在设备写出路径上无泄漏；natural 轮 gen1 行数（386）小于 cancel/kill9（412）与写出间隔（256 ms vs µs 级）如实反映该轮在架旧代更快耗尽于 B 首写出之前的差异（注入轮 A 供流提前终止），不影响判据。原轮（同场景旧口径）数值 718 行/412+306、discarded 180、stale_chunks 621/622 与本轮 cancel/kill9 轮一致，natural 轮 692 行为写出时刻口径下的真实写出数（提交侧 892−丢弃 200）。

进程隔离证据（natural 轮捕获于切换瞬间，另两轮独立 PID 对全列于 driver JSON）：

| 项 | session A | session B |
|---|---|---|
| 服务 PID | 1045109 | 1045116 |
| 临时 socket 目录（basename） | `diis-tts-MX0eF4`（0700） | `diis-tts-psUVUk`（0700） |
| VmRSS | 8,504 kB | 8,576 kB |
| ring memfd（dev:inode） | `00:01:624233` | `00:01:633001` |

两 PID 均存活于切换瞬间、目录与 memfd inode 互不相同；`open()` 两 session 后 pgrep 新增服务进程数 = 2（每 session 独占 OS 进程，绝非同进程多实例）。对照上游限制（RK-13，docs/20 §进程与拓扑）：LtVox 上游引擎依赖进程内全局可变状态（如 `stream8.cpp:319/331` 的全局 `ch8_acoustic_us` 与 arena 工作区绑定、忽略 `request_id`），同进程多实例必然串音串状态——服务二进制符号表见 [raw/service-globals-007-nm.txt](raw/p5-v10-e4/service-globals-007-nm.txt)（`nm "$SERVICE_BIN"` 数据段符号，构建目录随 `DIIS_E4_BUILD` 变量解析，Standards 3.3）；本验收的进程模型从结构上排除该冲突，以上为说明性断言而非判据。

取消/失败注入（各一轮，写出时刻账本重叠仍=0）：

- `cancel-switch`：切换中 `sessionA.cancel()` → 旧代在架 180 帧仍全部丢弃、迟到 621 块仍全部拒收、写出窗口交集=0；A 事件流终态唯一（cancel resolve 后新事件 = 0、零 `error`，引用 V3 语义 #58 契约，不新增服务侧行为）；A 服务进程与 0700 临时目录随 cancel 回收。
- `kill9-switch`：切换中对 A 服务进程 `kill -9`（PID 1045564 直接消失，无僵尸/孤儿）→ 切换语义不受影响：写出窗口交集=0、丢弃/拒绝计数与基线一致；A 客户端事件流收到恰好一个终态 `error {UNAVAILABLE, retryable:false}` 后流关闭、其后零事件（V3 语义）；B 进程不受波及（独立 OS 进程，51 块照常合成并播完 306 帧、零 error）。
- 泄漏断言（三轮全过）：每轮结束时两服务 PID 均不存在、两临时目录均不存在、pgrep 残留服务进程=0；整跑后 `final_orphan_service_pids=[]`；跑前后 `pgrep` 快照见 [raw/pids-before-007.txt](raw/p5-v10-e4/pids-before-007.txt)/[raw/pids-after-007.txt](raw/p5-v10-e4/pids-after-007.txt)（均无服务进程）。

- 治理：默认路由跑前后一致、自建播放节点残留 0（[raw/route-before-007-after.txt](raw/p5-v10-e4/route-before-007-after.txt)）；未触碰 Sink 60 持久配置/Source 61/null-sink 73；无 sudo；无 `/home` 硬编码（scratch 目录仅记录 basename）。
- 主观听感：用户音量约 5%（只读观测，未改写），段边界「无双重发声」听测复核**留人工位**——写出时刻账本口径已证明新旧代设备写出墙钟窗口无交集、且两代写出之间存在真实静音间隙（natural 256 ms 零填欠载，非重叠出声），人工可在同产物上复听确认；PCM/WAV 不入库，事件流与逐帧写出账本 JSONL 全量入库。

## 结论

`TEST-TTS-007`（E4）**PASS**（评审修复轮重跑，P0-1 修正口径）：两个独占 OS 进程的 LtVox session（ltvox-01/ltvox-02）经真实客户端在段边界完成切换，三轮（基线/切换中 cancel/切换中 kill -9）以 `pw_stream` **逐帧写出时刻账本**判定的新旧代写出墙钟窗口交集**均为 0**，逐行核对新代首写出后旧代写出样本亦为 0；旧 generation 切换后零输出（序位 + `submitted=账本+discarded` 恒等 + 写出游标稠密三重核对）；进程隔离（双 PID、独立 0700 scratch、互异 ring memfd、各自 RSS）与取消/失败注入下的零孤儿进程、零临时目录残留、事件流终态唯一全部机器复核成立（86 项 checks 全真）；听测主观项如实留人工复核位。度量不再由提交侧区间构造保证（见「度量方法修订」），矩阵与 `docs/11` 状态同步回填。
