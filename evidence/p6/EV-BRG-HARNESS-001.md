# EV-BRG-HARNESS-001 P6-V8 barge-in 端到端 harness CLI、外部回采检测与 E4 脚本（#77，非 TEST ID）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [交付物](#交付物) · [E3 自动化验证](#e3-自动化验证) · [运行隔离与清理纪律](#运行隔离与清理纪律) · [人工复核范式](#人工复核范式) · [诚实边界](#诚实边界) · [结论](#结论)

## 范围


工单 #77（P6-V8）的基础设施切片：barge-in 端到端 harness CLI、外部回采静音检测器、目标机 E4 驱动/分析脚本、运行隔离与清理纪律、人工复核范式，以及 `TEST-BRG-003/007/008` 的目标机 E4 执行入口。本记录只登记 **E3（CI/开发机自动化）** 能力与脚本验证，**不产出任何 E4 延迟/静音数字**；目标机 E4 实测结果见
[EV-BRG-003](EV-BRG-003.md)、[EV-BRG-007](EV-BRG-007.md)、[EV-BRG-008](EV-BRG-008.md)（当前按主 agent 裁决如实登记 BLOCKED：默认 Sink 用户音量被外部下调至 0.01，外部回采 4 kHz 探测 −60.65 dBFS 与底噪 −61.4 dBFS 不可分；待 V10 时间窗重跑）。

- harness CLI：`native/audio-worker/cli/barge_in_harness.cpp`（目标 `diis_barge_in_harness`，`DIIS_BUILD_PIPEWIRE_BACKEND=ON` 构建；`DIIS_BUILD_AEC=ON` 时链接路线 A APM，否则 `--aec apm` 明确拒启、`--aec off` 如实报 `UNAVAILABLE`）。
- 真实组合：`BackpressureSubmitter` → 冻结 P3 `PlaybackController`/`FrameRing` → `PlaybackSinkCore` → `PipeWirePlaybackSink`（运行时查询物理 Sink `node.name`）；显式 stop 后 `PlaybackControl::accept_stop` 产出三字段 `StopReceipt`，`PlaybackDrainGate::trigger` + `sink.trigger_cutoff()` 启用 fast-drain 截流；`AecReferenceTap` + `AECProvider`（off=诚实 `UNAVAILABLE`；apm=路线 A）+ `BargeInEngine`（能量 near-end + docs/05 状态机 + `decideBargeIn`）处理真实采集帧；`PlaybackControl` + 0600 UDS 控制面（与 `diis-playback-control-server`/Web 控制台同一套帧协议）。
- 外部回采：独立 `PipeWireDeviceBackend` 捕获流绑定运行时查询的 HDA 采集源（物理麦克风边界）；逐 10 ms 帧记录宽带 RMS、Hann 窗 Goertzel 播放探测频率电平（冻结为 4 kHz，10 ms 整数周期）、可选探测频率（003 的 3 kHz 插话夹具）与 WAV（持久盘，不入库）。`READY` 仅在外部回采实际观测到播放音后才发出；若采集端从未观测到播放音，harness 以 `tone_not_observed` 失败退出（杜绝「对着静音房间测静音」的恒真数字）。fast-drain 通过 `PipeWirePlaybackSinkConfig.max_buffer_bytes`（harness=4096，P5 默认 0 不变）约束 pw_buffer 预排队（DEC-P6-007）。
- 静音点：`LoopbackSilenceMonitor`（`core/loopback_silence_monitor.*`，编入 `diis_audio_core`，PipeWire-free 可单测）在 `accepted_ns` 之后寻找连续低于冻结阈值的 10 ms 帧并持续 ≥50 ms（默认 5 帧），确认帧时刻为保守判定点，同时记录 onset；`control.record_physical_silence(observed_ns, "external_loopback", ...)` 与 Stop Accepted 分开记录。
- 脚本：`scripts/acceptance/brg-e4-driver.ts`（E4 调度：007/008 每次 stop 独立进程 + 3 档 staging 水位；003 两个会话 20 次声学夹具插话 + Web 控制台/CLI 双入口显式停止）、`scripts/acceptance/brg-e4.py` + `brg_e4_lib.py`（独立重算静音点、账本恒等与判决）、`scripts/acceptance/brg-e4.sh`（Profile V 快照/还原、设备空闲门、残留核对）、`src/playback/stop-cli.ts`（ADR-013 本地 CLI 显式停止入口，`npm run playback:stop`）。

## 交付物


| 文件 | 职责 |
|---|---|
| `native/audio-worker/core/loopback_silence_monitor.{h,cpp}` | 外部回采探测频率 dBFS 与 ≥50 ms 静音确认（PipeWire-free） |
| `native/audio-worker/cli/barge_in_harness.cpp` + `CMakeLists.txt` 目标 | 真实服务/sink/截流/StopReceipt 控制面/可选真 AEC/外部回采采样/账本导出 |
| `src/playback/stop-cli.ts` + `package.json`（`playback:stop`、`test:native:brg:target`） | ADR-013 CLI 显式停止入口与目标机 E4 入口 |
| `scripts/acceptance/brg-e4-driver.ts`、`brg-e4.py`、`brg_e4_lib.py`、`brg-e4.sh` | E4 采集、独立复核判决、Profile V/清理纪律 |
| `tests/python/test_brg_e4_stats.py`、`tests/unit/stop-cli.test.ts`、`native/audio-worker/tests/loopback_monitor_tests.cpp` | E3 自动化测试（分析逻辑、CLI、检测器） |

## E3 自动化验证


| 命令 | 结果 |
|---|---|
| `ctest --test-dir build/native -R loopback --output-on-failure`（默认 OFF 构建，零 WebRTC/PipeWire 依赖） | `diis_loopback_monitor_tests` 7/7 PASS（2 kHz 满幅度读数、幅度比例与 off-band 拒读、50 Hz 环境泄漏抑制、无效输入底噪、hold/首确认不可覆盖、tone/discontinuity 重置、严格阈值） |
| `npm run test:native:model-services` | 20/20 ctest PASS（合入 V4 后；含 `diis_loopback_monitor_tests` 与 `diis_aec_pw_probe_tests`；默认 OFF 构建零 WebRTC 依赖） |
| `ctest --test-dir build/native-brg --timeout 300`（`DIIS_BUILD_PIPEWIRE_BACKEND=ON DIIS_BUILD_AEC=ON`） | 18/18 PASS（合入 V4 后；含 `diis_aec_apm_tests`、`diis_barge_in_harness` 链接构建） |
| `python3 -m unittest tests.python.test_brg_e4_stats -v` / `.venv/bin/ruff check scripts tests/python` | 7/7 PASS；ruff clean（007/008 阈值与样本量、回执/前沿、账本恒等与游标、独立静音重算、003 双入口/声学夹具/零自动打断与显式停止、smoke 不宣称 PASS 均覆盖 FAIL 分支） |
| `node --test --experimental-strip-types tests/unit/stop-cli.test.ts` | 2/2 PASS（真实 UDS 握手 + `playback.explicit_stop` + 三字段 StopReceipt + 单调时钟戳；缺 socket 非零退出） |
| `scripts/acceptance/brg-e4.sh --case smoke`（设备空闲门路径） | 设备被占用时返回 `rc=3` 且不发声、不改路由、无残留（`device_busy=true`）；空闲时进入 smoke/正式轮 |
| `npm run check` | PASS（lint/lint:python/typecheck/test:unit 21/21/test:python/validate:docs `TOTAL_FAIL 0`；合入 V4 后复跑） |

## 运行隔离与清理纪律


- **设备空闲门**：任何真实出声前检查 `pactl list short modules` 无 `echo-cancel` 模块、`pgrep` 无 `aec-poc|p6-v4|zh-barge-record|diis_barge_in_harness|tts-e4-0` 进程；不满足即记录 `DEVICE BUSY` 并以 `rc=3` 停止，不启动 harness、不造数。
- **Profile V**：运行前后 `pactl get-default-sink/source` 与 `wpctl status` 快照，漂移时 trap 还原；只使用运行时查询的稳定 `node.name`；不加载/卸载模块、不写系统配置、无 sudo；不触碰他人节点。
- **清理**：驱动 `try/finally` 终止 harness/console/stop-cli、删除临时 socket 目录（`mkdtemp` 0700）；wrapper `trap cleanup EXIT` 还原路由；收尾核对 residual harness 进程=0、相对运行前新增 echo-cancel 模块=0、自建播放/采集流节点=0。
- **原始产物**：回采 WAV/JSONL、账本、观测流、控制日志与 harness 日志一律落持久盘（`--out-dir`），不入 git；入库仅小型汇总 JSON（不含 `/home` 绝对路径）。

## 人工复核范式


- 脚本为每次 stop 试验保留外部回采 WAV 与逐帧 JSONL（持久盘，按 trial/session 分目录），并为 003 的 20 个声学夹具窗口保留起止时刻标注与外部回采 3 kHz 电平、门控判决观测流。
- 汇总 JSON 列出每个 trial/session 的原始相对路径、回采电平与判决检查；负责人按 docs/23 §证据采集与人工复核 抽听（误触发/漏检事件全量、其余 ≥10%）并在对应 `EV-BRG-003/007/008` 的「人工复核」栏签名。脚本不代签；未签前如实标注「人工复核位待负责人」。

## 诚实边界


- 本记录仅 E3；`diis_loopback_monitor_tests` 的合成信号验证不冒充 E4 物理静音测量。
- 外部回采仪器定义（4 kHz 播放探测频率 + Hann 窗 Goertzel + 阈值 −54.0 dBFS/保持 50 ms）来自校准 smoke（`probe4k-20261227-001234`，不计分）并在正式 E4 跑分前冻结于 `evidence/p6/brg-e4-freeze.json` 与 `DEC-P6-005` 修订 2；宽带 RMS 同步记录但不作为判定量。首轮 0.07 音量下的 2 kHz 标定因运行中外部音量变化（0.07→0.03→0.01）与首版缓冲实现抖动被修订替代，作废不记分（`evidence/p6/raw/brg-e4/aborted-attempts.json`）。
- 003 的 20 次近端激励为脚本生成的 3 kHz 声学脉冲（250 ms、幅度 0.9）经同一物理默认 Sink 播放、由 HDA 外部回采确证到达麦端（夹具标注，非 zh-barge 真人口述；真人语料实录与 001/002 归 V10/P6.5），登记 `DEC-P6-006`。

## 结论


工单 #77 的 harness CLI、外部回采静音检测、E4 驱动/分析脚本、设备空闲门/Profile V 清理纪律与 E3 测试已落地并通过。目标机 E4 三项（`TEST-BRG-003/007/008`）按主 agent 裁决如实登记 **BLOCKED**（默认 Sink 用户音量被外部下调至 0.01，外部回采探测与底噪不可分；两次作废尝试不记分），待 V10（#79）负责人时间窗按冻结口径重跑；详见各自证据记录与 `lifecycle/P6/03-TEST-REPORT.md`。
