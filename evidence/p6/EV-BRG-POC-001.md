# EV-BRG-POC-001 P6-V4 AEC 路线 B 适配器与双路线同素材对照 POC（#73，非 TEST ID）

> 文档版本 0.3.1 ｜ 状态：Draft ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围与证据等级](#范围与证据等级) · [运行期加载卸载与快照断言](#运行期加载卸载与快照断言) · [同素材双路线六维对照](#同素材双路线六维对照) · [长时纯回声 smoke 与采集稳定性](#长时纯回声-smoke-与采集稳定性) · [OQ-07 结论与落选路线地位](#oq-07-结论与落选路线地位) · [诚实边界与 NOT COVERED](#诚实边界与-not-covered) · [复现与原始数据](#复现与原始数据)

> **非 TEST ID 评估证据**：本轮为 OQ-07 / ADR-021 双路线 POC 数据，不构成 `TEST-BRG-001..010` 任何 PASS，也不计入 E4 正式跑分判定。`TEST-BRG-*` 状态维持 PLANNED/NOT RUN。

## 范围与证据等级

工单 #73（P6-V4）实施路线 B `module-echo-cancel` POC 适配器并在目标机对双路线做同素材六维对照。证据等级分道：

| 部分 | 等级 | 性质 |
|---|---|---|
| 路线 B 适配器（冻结 `AECProvider`、`(estimated)` health、能量单源 near_end、代次/reset 作废、生命周期接缝） | **E3** | `diis_aec_pw_probe_tests` 10 例确定性单测（Fake `PwEchoCancelControl`，无设备/无 PipeWire 依赖） |
| 路线 B 运行期加载/卸载 + 快照 diff 断言 | **受控数字回环**（目标机 PipeWire 1.6.4 实机加载/卸载；非物理声学边界，非 TEST ID） | 真实 `pactl load-module module-echo-cancel` / `unload-module`，Profile V 前后快照 |
| 双路线同素材六维对照（ERLE/回声残留、收敛、CPU、内存、可观测性、集成成本） | **受控数字回环（非物理声学边界，非 TEST ID）/适配器 E3** | 真实 WebRTC APM 与真实 PipeWire `libpipewire-module-echo-cancel.so` 处理；同一素材、同一回环采集链路、同一外部 ERLE 脚本；不等同 docs/23:16 的 E4（目标设备外放 + 外部回采） |
| 长时纯回声 smoke（60 s 连续 3 轮有效；10 min 尝试受采集断点影响不采用） | **受控数字回环（非物理声学边界，非 TEST ID）** | 双路线同素材长时纯回声 smoke，仅验证无自动误打断与连续性；不作 001 判定 |

环境（实测）：PipeWire 1.6.4 + WirePlumber 0.5.14 + pipewire-pulse 15.0.0（`pactl info`）；默认 Sink `alsa_output.pci-0000_03_00.6.analog-stereo`，默认 Source `alsa_input.pci-0000_03_00.6.analog-stereo`；系统模块 `/usr/lib/x86_64-linux-gnu/pipewire-0.3/libpipewire-module-echo-cancel.so` 存在但未配置随启动加载；已预装/已源码构建 `libwebrtc-audio-processing` v1.3 持久盘 prefix（见 `EV-BRG-BUILD-001`）。

材料（确定性合成，非实录）：20 s 远端语音样合成信号（谐波 formant 脉冲 + 0.2 s 前导静音 + 0.3 s 停顿，RMS 约 −18 dBFS）+ 注入回环采集链路的 −52 dBFS 环境噪声 + 0.2 s 近端对齐 pilot（仅用于 raw/cleaned 样本对齐，已从分析时间线裁掉）。材料 SHA-256 与字节数随原始数据 JSON 入库。**zh-barge 实录真插话子集尚未采集（Q2 时间窗待 P6-V5），本轮不使用也不冒充 zh-barge 素材。**

控制口径：
- 全部音频仅在自建 transient null-sink `diis-poc-loop` 与 echo-cancel 虚拟节点之间流转；不向物理默认 Sink 播放；不触碰既有他人 `null-sink` 节点；
- 路线 B 模块经 `pactl load-module module-echo-cancel source_name=diis-poc-ec-source sink_name=diis-poc-ec-sink source_master=diis-poc-loop.monitor sink_master=diis-poc-loop aec_method=webrtc rate=48000 channels=2` 在时间窗内加载，结束时 `pactl unload-module` 卸载；
- WirePlumber 0.5.14 默认策略会把 Playback 流重路由到默认 Sink（P5-V7 已知事实），脚本用 `pw-link` 只重连本脚本自建流端口（`echo-cancel-playback`、`diis-poc-*`），录制流以 `pw-cat --record --target 0` 起始未连接再由脚本显式连到自建源，默认路由/他人节点零改动；
- 路线 A 回放输入：同一录制 raw 采集 + 同一参考信号；因 null-sink 回环本身仅约 2 ms 延迟（低于 WebRTC AEC3 稳定延迟范围），回放时为路线 A 参考保留 20 ms 名义声学路径延迟（与路线 B 模块看到的真实图路径分别如实记录）；ERLE 计算前用近端 pilot 1 将 route B raw/cleaned 样本级对齐，并用播放后 pilot 2 验证漂移 `drift_samples=0`。

## 运行期加载卸载与快照断言

脚本：`scripts/acceptance/aec-poc-pw.sh`（`--smoke` 仅加载/卸载与快照断言；默认完整双路线 POC；`--out-dir` 持久盘、拒绝 `/tmp` 与仓库内路径；音频不入库）。快照/断言工具 `scripts/acceptance/aec_poc_snapshot.py`。

运行期加载/卸载：
- 2026-12-26T15:38:18Z–15:38:21Z（UTC；本地 23:38）`--smoke` 运行：加载 `module-null-sink`（id 536870917）+ `module-echo-cancel`（id 536870918），1 s 后按 id 卸载；8 项断言全 PASS。
- 20 s 正式 POC 运行：`run_meta.json` `started_at_utc=2026-12-26T15:41:53Z`，`finished_at_utc=2026-12-26T15:42:23Z`；模块 id 536870918；卸载后断言全 PASS。
- 60 s 连续 3 轮 smoke（`15:54:34Z–15:55:45Z`）与 10 min 尝试（`15:55:xxZ` 起）：同一脚本、同一断言；均见下方「长时纯回声 smoke 与采集稳定性」。

前后快照 diff 断言（`snapshot-diff.json`，完整记录在原始数据 JSON 的 `snapshot_diff`）：

| 断言 | 结果 | 实测事实 |
|---|---|---|
| `default_sink_restored` | PASS | 前后均为 `alsa_output.pci-0000_03_00.6.analog-stereo` |
| `default_source_restored` | PASS | 前后均为 `alsa_input.pci-0000_03_00.6.analog-stereo` |
| `modules_restored` | PASS | 模块集合（id/name/args）前后完全一致（58 个模块，含预置 `module-null-sink`，无 echo-cancel/diis-poc 残留） |
| `nodes_restored` | PASS | 无新增 `Audio/Sink`/`Audio/Source` 图节点或 `diis-poc-*`/`echo-cancel-*` 前缀节点（20 s/60 s 轮前后节点数 12/12、13/13；长时轮出现的无关用户应用 `Stream/Output/Audio` 客户端节点不计为测试残留） |
| `zero_residual_nodes` | PASS | 无新增 `diis-poc-*` / `echo-cancel-*` 节点 |
| `zero_residual_modules` | PASS | 无新增 echo-cancel/diis-poc 模块 |
| `config_files_unchanged` | PASS | 867 个音频配置文件（`/etc/pipewire`、`/etc/pulse`、`/etc/wireplumber`、`/usr/share/pipewire`、`/usr/share/alsa`、`/usr/share/wireplumber`、用户 `~/.config/{pipewire,pulse}`、`~/.pulse`）内容 sha256/size/mtime 完全一致，修改/新增/删除均为 0 |
| `preexisting_nodes_preserved` | PASS | 运行前既有图节点（物理 HDA 设备、RNNoise filter、他人 null-sink 等；不含无关用户应用瞬态 `Stream/*` 客户端节点）全部原样保留 |

结论：POC 时间窗内运行期加载/卸载满足 Profile V（ADR-017）边界：默认路由还原、零残留模块/节点、配置文件零写入、未触碰他人节点/系统服务。

实施偏差（记录于 `DEC-P6-004` 与 ADR-021 迁移策略）：加载使用 `pactl load-module module-echo-cancel` 而非一次性 `pw-cli load-module`。原因：一次性 `pw-cli` 加载的模块属于其客户端本地上下文，命令退出即销毁，无法在时间窗内保持模块运行；`pactl` 入口（pipewire-pulse 既有组件，非新依赖）映射到同一个 `libpipewire-module-echo-cancel.so` 并返回数字模块 id 供可靠卸载。脚本前后快照与 diff 仍证明零系统配置写入与零残留。

## 同素材双路线六维对照

20 s 素材（2030 个 10 ms 帧，2000 帧参考 + 30 帧尾；250 个 100 ms ERLE 窗口、50 ms hop；远端正向窗由对齐后参考 RMS > −40 dBFS 选出）。ERLE(t)=10·log10(Σmic²/Σresidual²)，16-bit 量化底噪上限说明：残差为数字零时以 16-bit LSB 量化底噪封顶（单窗 cap 约 101 dB）；本轮两路线 `digital_zero_windows=0`，未触发封顶。

| 维度 | 指标 | 路线 A：进程内 WebRTC APM | 路线 B：PipeWire `module-echo-cancel` POC |
|---|---|---|---|
| 回声消除效果 | 外部 ERLE 中位数 / p10 / p90（dB） | **36.33 / 28.01 / 39.22**（min 26.68，max 39.83，mean 34.86；250 窗） | **80.10 / 71.68 / 82.98**（min 12.30，max 84.37，mean 78.30；250 窗） |
| 回声残留 | 纯远端单讲 20.3 s 门控误打断次数 | **0 / 2030 帧**（`AEC_NOT_CONVERGED` 230，`NO_NEAR_END` 1800，`OK` 0） | **0 / 2030 帧**（`AEC_NOT_CONVERGED` 499，`NO_NEAR_END` 1531，`OK` 0；`TOO_SHORT` 0） |
| 收敛 | 适配器 health `CONVERGED`（自 reference_attached） | **2300 ms**（`ADAPTING`→`CONVERGED`；APM 内部 ERLE p50 6.19 dB 达阈值） | **4990 ms**（`ADAPTING (estimated)`→`CONVERGED (estimated)`；估计口径） |
| 收敛 | 外部 ERLE 达中位−3 dB 且持续 1 s | **1250 ms**（自 onset 1049 ms；阈值 33.33 dB） | **5550 ms**（自 onset 5349 ms；阈值 77.10 dB） |
| CPU | 每帧处理耗时（适配器，10 ms 帧） | mean **98.9 µs**，p50 100.5，p95 121.5，p99 141.7，max 931.9 µs；总计 211.2 ms / 20.3 s = 单核 **1.040%** 等效 | 适配器 replay mean **1.92 µs**（p95 2.12，p99 2.29 µs；总 7.69 ms = 0.038%）；**模块 DSP 在 pipewire-pulse**：播放期 6.90% 单核（1460 ms/20.56 s），空闲 1.96%；系统 PipeWire 进程合计空闲 2.94%→播放 8.79%（delta ≈ +5.84%） |
| 内存 | RSS/PSS 增量（对照 docs/09 70 MB 预算） | 适配器（probe 进程）：PSS **+2731 KB**，RSS +3288 KB，采样峰值 RSS 6940 KB；全在预算内 | 适配器 replay：PSS +75 KB，RSS +464 KB；**模块/图外系统侧**：pipewire-pulse PSS **+11075 KB**（空闲加载态），pipewire 主进程 +22801 KB（含 transient 图缓冲），系统侧合计 PSS +33624 KB；卸载后回落到基线的 −1611 KB 漂移；全在 70 MB 预算内 |
| 可观测性 | health / near_end 来源与字段级清单 | **引擎内部状态**：health 取自 APM `echo_return_loss_enhancement`、`divergent_filter_fraction`、`residual_echo_likelihood_recent_max`；near_end=APM 内建 `voice_detected` + 能量双源融合；`health_is_estimated=false`；`reference_gap` 由 V2 层拼接 | **仅估计**：模块不暴露收敛/残差/VAD 状态；health=cleaned 残差能量估计（`health_is_estimated=true`、`health_label()` 必带 `(estimated)`、`health_basis()` 明示无引擎状态）；near_end=能量单源（无 VAD，`near_end_source` 明示）；估计收敛 4990 ms 与外部 ERLE 5550 ms 有约 0.56 s 口径差且无引擎内证 |
| 集成成本 | 依赖/构建/审批/冻结件侵入 | 新第三方源码 pin（v1.3，BSD-3-Clause + abseil Apache-2.0 已登记）；持久盘 prefix；`DIIS_BUILD_AEC` 默认 OFF + pkg-config 拒配 11 例；适配器 TU + `diis_aec_poc_probe`；P3/P5 冻结件与冻结 schema 零改动 | 零新依赖（系统模块已存在）；运行期加载/卸载脚本 + 快照/还原纪律；WirePlumber 策略需重连自建流端口；DSP 位于 pipewire-pulse 进程外部、需系统配置审批边界；适配器 TU + 单测；P3/P5 冻结件与冻结 schema 零改动 |

数据要点（不美化）：
- 路线 B 在受控 null-sink 回环下外部 ERLE 显著更高（模块内 WebRTC AEC 对数字回环近零残差）；路线 A APM 外部 ERLE ~36 dB 仍满足 `TEST-BRG` 方向性回声抑制需求，且其 health 来自引擎内部状态而非估计。
- 路线 B 的 health 只能估计：`ADAPTING (estimated)` 窗内强制 near_end=`UNKNOWN`，估计收敛 4990 ms 与外部 ERLE 稳定点 5550 ms 不一致；模块无 VAD，near_end 仅能量单源，存在把强回声当近端的结构风险（已在适配器中以保守 residual 估计降低）。
- 路线 A 的 APM 内部 ERLE 统计（p50 6.19 dB，受 AEC3 默认 `erle.max_l=4` 上限约束）与外部回环 ERLE（36 dB）口径不同，两者分别记录、不混用。
- CPU/内存测量是**单轮 20 s、目标机当前桌面会话下**的实测（PipeWire 进程含其他常驻流基线；空闲基线已单列，未做多次统计显著性）；仅用于路线量级对照与 RK-12 预算检查，不冒充长期功耗统计。

## 长时纯回声 smoke 与采集稳定性

- **60 s 连续 3 轮有效 smoke**（`run-60s-test`，`run_meta` `2026-12-26T15:54:34Z–15:55:45Z`，ref 20 s × 3 连续单文件播放）：`alignment.pilot2.drift_samples_vs_pilot1=0`、`ref_correlation=0.886`（首段相关；全程 raw 对齐 tiled 参考）；750 个 100 ms ERLE 窗口；路线 A 外部 ERLE 中位 **36.42 dB** / p10 **28.09 dB**，路线 B **79.70 / 71.03 dB**；两路线门控误打断 **0 / 7530 帧**（`OK=0`）；路线 A `CONVERGED` 2360 ms，路线 B `CONVERGED (estimated)` 4990 ms；8 项快照 diff 全 PASS；音频只写持久盘。该轮证明 3 个 loop 边界连续、无采样漂移、无自动误打断。
- **10 min 纯回声尝试（600 s，30 loop）不采用为稳定性判定**：首轮发现 `for … cat ref.pcm` 逐次重启管道在文件边界产生欠载间隙；脚本改为单次连续 `ref_play.pcm` 后重跑（`run-10min-smoke2`，`15:55:xxZ` 起）。第二次在共享桌面会话下仍于约 **465–469 s** 出现录制侧时间线断点：raw 相对 tiled 参考的相关 lag 从 0 跳变为 −256 → −768 样本（约 16 ms 采样丢失/滑移），随后相关坍塌；pilot 2 测得 raw↔cleaned 相对漂移 1536 样本；离线路线 A 回放因此在约 466.8 s 后丢失回声延迟锁定（之后门控 `OK=6307`，ERLE 中位降至 0.34 dB），路线 B 录制 ERLE 中位降至 55.94 dB（门控 `OK=0`）。这是**录制/调度侧断点伪影**，不是有效的纯回声引擎稳定性数据，故**不用于 OQ-07 裁决、不计入 001**；原始 10 min 数据留在持久盘未入库。诚实结论：本机共享桌面条件下 10 min 连续录制未取得无断点样本（长时采集稳定性限制登记在 `DEC-P6-004`）；正式 `TEST-BRG-001`（3×10 min，E4，含外部回采）仍归 #79/P6.5 执行，本切片保持 NOT RUN。

## OQ-07 结论与落选路线地位

OQ-07：「使用 PipeWire echo-cancel 还是进程内 WebRTC APM（前者难以观测收敛状态）｜P6 双方案 POC｜P6」。

数据事实（先于结论）：
1. 可观测性：路线 A 的 health/near_end 可直读引擎内部状态（APM 统计 + VAD+能量双源）；路线 B 模块不暴露收敛/残差/VAD 状态，health 必须估计并标注 `(estimated)`，near_end 只能能量单源。
2. 本 POC 中路线 B 在受控 null-sink 回环下 ERLE 更高，但估计收敛（4990 ms）与外部 ERLE 稳定（5550 ms）存在口径差，且估计无法由引擎侧交叉验证；路线 A 外部 ERLE 达中位−3 dB 并持续 1 s 为 1250 ms（APM 内部健康判据 2300 ms），满足 10 s 收敛线方向。
3. 保护链路与工程面：路线 A 进程内、样本级参考、可确定性 CI；路线 B 依赖图内模块、WirePlumber 重路由需 pw-link 重连、DSP 在 pipewire-pulse、系统配置审批边界。
4. 资源：两路线 PSS/RSS 均在 70 MB 预算内；路线 B 系统侧 PSS 增量约 33.6 MB，路线 A 适配器 PSS 增量约 2.8 MB（口径不同，均单列）。

**结论（登记 `DEC-P6-003`）**：选**路线 A（进程内 WebRTC APM）**为验收链路 AEC 引擎路线；**路线 B（PipeWire `module-echo-cancel` POC 适配器）落选，保留为 POC-only 对照适配器**，不进验收运行链路；其估计口径与单源 near_end 限制永久如实披露。ADR-021 更新为 Accepted。OQ-07 结论写入 docs/13 进展段；OQ 表状态保持 **Open**，待 P6 独立门禁人工签字后由 #80 关闭。

## 诚实边界与 NOT COVERED

- **物理声学路径 NOT COVERED**：本轮外放/采集点是 transient null-sink + monitor 受控回环（非物理扬声器→麦克风声学耦合、无房间反射/非线性/增益漂移）；路线 A 回放保留了 20 ms 名义声学延迟只是避免 AEC3 0–2 ms 回环延迟失真，不等同物理实测。`TEST-BRG-001..010` 的外放 E4 结论与 OQ-11 五项指标仍待 #77/#78/#79 在物理设备/实录素材上执行。
- **zh-barge 实录子集 NOT COVERED**：素材计划已批准（Q2），实录时间窗未到（P6-V5）；本 POC 使用确定性合成语音样材料，不冒充 zh-barge 20 条真插话。
- **正式 001/002/009/010 判定 NOT RUN**：60 s smoke 与 10 min 尝试均不构成 001 判定（10 min 尝试另受共享桌面录制断点影响，不采用）；001/002/009/010 的 30 min / 50 次 / ≥2 h / 60 格矩阵仍归后续目标机 E4 切片。
- **OQ-08 耳机路径 NOT COVERED (no hardware)**（RK-18），本切片不做虚拟节点替代。
- **E3/E4 分道**：`diis_aec_pw_probe_tests` 的 10 例为 E3 确定性单测，不产 E4 物理数字；路线 B 适配器 `health` 为估计值，报告中始终带 `(estimated)` 标注，`health_is_estimated()`/`health_label()`/`health_basis()` 字段可证。
- **未改冻结面**：`schemas/diis-v0.3.schema.ts`、P3 `FrameRing`/`PlaybackController`/`PipeWireDeviceBackend` 零改动。

## 复现与原始数据

原始数据（入库，无音频）：[EV-BRG-POC-001-data.json](EV-BRG-POC-001-data.json)（20 s 双路线完整 summary：材料 SHA-256、对齐参数、外部 ERLE 统计、probe 统计、CPU/RSS/PSS、PipeWire 进程 CPU/PSS 增量、快照 diff 断言）、[EV-BRG-POC-001-erle.csv](EV-BRG-POC-001-erle.csv)（100 ms 窗口 ERLE 时序曲线）、[EV-BRG-POC-001-60s-smoke.json](EV-BRG-POC-001-60s-smoke.json)（60 s 连续三轮 smoke summary；10 min 尝试数据留持久盘未入库）。

复现命令：
```bash
cmake -S native -B build/native-aec -G Ninja -DDIIS_BUILD_AEC=ON && cmake --build build/native-aec
npm run test:native:model-services   # 默认 OFF 构建含 diis_aec_pw_probe_tests（E3）
scripts/acceptance/aec-poc-pw.sh --smoke --out-dir "$XDG_DATA_HOME/diis/eval/aec-poc/smoke"
scripts/acceptance/aec-poc-pw.sh --out-dir "$XDG_DATA_HOME/diis/eval/aec-poc/run-20s" --ref-seconds 20 --loops 1
scripts/acceptance/aec-poc-pw.sh --out-dir "$XDG_DATA_HOME/diis/eval/aec-poc/run-60s" --ref-seconds 20 --loops 3
```
（10 min 轮可用 `--loops 30` 复现；本机共享桌面下需独占时间窗，本切片 10 min 录制出现采集断点未采用，见 `DEC-P6-004`。）
音频（`ref.pcm`/`raw.wav`/`clean_b.wav`/probe PCM）只写持久盘 `$XDG_DATA_HOME/diis/eval/aec-poc/…`，脚本拒绝 `/tmp` 与仓库内路径，仓库只保存 metrics JSON/CSV 与本记录。
