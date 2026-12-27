# EV-BRG-SIM-001 P6 软件仿真声学回路（E3，非 E4）—— TEST-BRG-003 / 007 / 008 首批实测

> 文档版本 0.1.0 ｜ 状态：Recorded（E3 软件仿真，非 E4） ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[结论与等级](#结论与等级) · [裁决与冻结](#裁决与冻结) · [仿真回路与连通性](#仿真回路与连通性) · [命令（可复现）](#命令可复现) · [003 结果](#003-结果) · [007-008 结果](#007-008-结果) · [smoke 标定](#smoke-标定) · [仿真语料](#仿真语料) · [隔离与清理](#隔离与清理) · [局限与诚实性边界](#局限与诚实性边界) · [人工复核位](#人工复核位)

## 结论与等级


**结论：E3 软件仿真（受控数字声学回路），不是 E4 目标机实测。** 本记录只证明软件仿真管线可复现、仿真回路内 003/007-008 判据在沿用冻结阈值下成立；**不得**把本记录数字写入 E4 验收表或把 TEST-BRG-003/007/008 改为 PASS。

- 等级：`E3` / `E3-sim`；所有汇总 JSON `evidence/p6/sim-*.json` 均带 `env_level="E3-sim"`、`evidence_level="E3"`、`formal_e4=false`、`claims_e4_pass=false`、`verdict=SIM_PASS/SIM_FAIL/SIM_INFO`、`verdict_raw` 原样保留。
- 正式设备项状态**未改变**：TEST-BRG-003/007/008 仍为 **BLOCKED**（E4 待测）；TEST-BRG-001/002/009/010 保持 **PLANNED / NOT RUN**（无 E4 数字）。docs/11 判据原文、阈值、状态 token 与矩阵状态列零改动；仅在证据列补充本 E3 仿真注记，并在 docs/23 增补「软件仿真模式」小节。
- 阈值未放宽：仿真沿用 `evidence/p6/brg-e4-freeze.json` 的冻结阈值/仪器（DEC-P6-005 修订 2：外部回采 −54.0 dBFS / 50 ms、tone present −52.0 dBFS / 3 帧、stimulus 3 kHz / −56.0 dBFS；007 p95≤50 ms、008 p95≤250 ms；003 自动打断=0、显式停止有效）与样本量（003 每入口 20 次；007/008 三档水位各 10 次共 30 次）。
- 仿真专用标定参数单独落 `evidence/p6/brg-e4-sim-freeze.json`（DEC-P6-013，`recorded_at=2026-12-27T08:47:35+08:00`，早于本次任何仿真数据），不改正式 freeze。

## 裁决与冻结


- **DEC-P6-013**（`lifecycle/P6/04`）：负责人 2026-12-27 裁决「实际录制不便，用软件模拟」；仿真证据 E3 级；E4 保持 BLOCKED；无阈值放宽；仿真专用标定参数写入独立仿真 freeze（时间戳先于数据）。
- 仿真 freeze：`evidence/p6/brg-e4-sim-freeze.json`（schema `diis.brg-e4-sim-freeze.v1`，`dec=DEC-P6-013`，`evidence_level=E3`，`formal_e4=false`，`recorded_before_formal_data=true`）。其中仿真专用参数：`playback_sink=diis-sim-playback`、`mic_sink=diis-sim-mic`、`capture_source=diis-sim-mic.monitor`、`loopback_source=diis-sim-playback.monitor`、`loopback_latency_msec=5`、`echo_path_gain=0.25`（−12.04 dB 线性等效路径衰减；以播放源电平实现：`playback_tone_level=0.225=0.9×0.25`，`module-loopback` 本身单位增益；**不使用任何设备/流音量 API，不写持久音频配置**）。
- 阈值/仪器/样本量字段与正式 freeze 完全一致（冻结校验 `PASS sim-thresholds-not-widened`、`PASS sim-formal-freeze-unchanged`）。

## 仿真回路与连通性


目标机事实：PipeWire 1.6.4 + WirePlumber 0.5.14；默认策略把 Playback 流送到默认物理 Sink、Capture 流送到默认物理 Source，忽略 `target.object`/`remote_node`（`core/pipewire_playback_sink.cpp:55-63`）。因此仿真脚本自建节点并只移动**自己的**流端口：

```text
diis-sim-playback (null-sink; harness 播放目标)
   └─ monitor ─► module-loopback (latency_msec=5, 单位增益) ─► diis-sim-mic (null-sink)
                                                                 └─ monitor = capture source (diis-sim-mic.monitor)
近端注入：pw-play --target=0 <wav> ─► pw-link 自己端口 ─► diis-sim-mic:playback_{FL,FR}
```

- 连通性验证（脚本启动断言 + 原始快照）：节点 `diis-sim-playback` / `diis-sim-mic` / 源 `diis-sim-mic.monitor` 存在；`pw-link -l` 含 `diis-sim-playback:monitor_FL -> input.loopback-*:input_FL` 与 `output.loopback-*:output_FL -> diis-sim-mic:playback_FL`；原始快照留持久盘 `governance/links-setup.txt`、`governance/wpctl-before.txt`、`governance/relink.log`。
- 自有流重连：`scripts/acceptance/brg-e4-sim-relink.py` 只处理 `diis_barge_in_harness:output_*` → `diis-sim-playback:playback_*`、`diis-sim-mic:monitor_*` → `diis_barge_in_harness:input_*`（断开策略给物理默认 Sink/Source 的链接）；从不触碰其他节点/流，不改默认路由。运行日志见各 raw 目录 `governance/relink.log`。
- 回声电平可证伪（003）：仿真中真实 4 kHz 播放音确实进入 capture——web 会话 1557 帧中 1538 帧 `tone_dbfs>=-52`（中位 **−34.63 dBFS**，`ready_tone_dbfs=-34.63`），cli 会话 1546 帧中 1530 帧（中位 −34.63 dBFS）；近端 3 kHz 夹具脉冲到达 capture（web 512 帧、cli 513 帧 `probes["3000.00"]>=-56`，峰值 **−0.92 dBFS**）。因此「AEC 不可用 → 检测到近端」判据在仿真回路内可证伪，非恒真。
- 环境（`governance/env.txt`）：Linux 6.18.63-amd64-desktop-rolling x86_64；Node v24.18.0；libpipewire 1.6.4；默认物理 Sink `alsa_output.pci-0000_03_00.6.analog-stereo`（只读音量 0.06）、默认物理 Source `alsa_input.pci-0000_03_00.6.analog-stereo`（只读音量 0.50）全程未改。

## 命令（可复现）


在仓库根目录（`p6/sim` worktree）执行；原始产物默认落持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/brg-sim/<case>-<stamp>/`（WAV/JSONL/日志/治理快照不入 git），仓库只收 `evidence/p6/sim-<case>.json` 小型汇总。

```bash
# 构建（目标机已构建；纯 CPU，无物理出声）
cmake -S native -B build/native-brg -G Ninja -DDIIS_BUILD_PIPEWIRE_BACKEND=ON -DDIIS_BUILD_AEC=ON \
  && cmake --build build/native-brg --target diis_barge_in_harness

# 仿真 freeze 校验（E3 标签 + 阈值未放宽 + 正式 freeze 不变）
.venv/bin/python scripts/acceptance/brg_e4_sim_lib.py \
  --check-freeze evidence/p6/brg-e4-sim-freeze.json --formal evidence/p6/brg-e4-freeze.json

# 首批仿真运行（串行；每个 case 自带建/拆节点、连通断言、治理与清理）
scripts/acceptance/brg-e4-sim.sh --case smoke   --summary-dir evidence/p6
scripts/acceptance/brg-e4-sim.sh --case 003     --summary-dir evidence/p6
scripts/acceptance/brg-e4-sim.sh --case 007-008 --summary-dir evidence/p6

# 等价 npm 入口
npm run eval:brg:sim -- --case 003 --summary-dir evidence/p6
```

- 驱动复用：`brg-e4-driver.ts` 仅新增显式 `--simulation` 分支（`env_level=E3-sim`、近端 `pw-play --target=0` + 自有端口 `pw-link` 到 `diis-sim-mic`、仿真 takes 清单分支）；正式 E4 路径的 sink/capture 参数、near-end 播放与清单校验行为不变。
- 分析器：`brg-e4.py --simulation` 调 `brg_e4_sim_lib.adapt_simulation_summary` 统一改标 E3-sim（`claims_e4_pass=false`，`verdict=SIM_PASS/SIM_FAIL`/`SIM_INFO`），并将治理摘要并入汇总的 `governance` 字段；正式（无 `--simulation`）分支行为不变（原 `tests/python/test_brg_e4_stats.py` 等回归通过）。
- 本次原始目录 basename：`smoke-20261227-085327`、`003-20261227-085329`、`007-008-20261227-085402`（持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/brg-sim/` 下）。

## 003 结果


汇总：`evidence/p6/sim-003.json`（`verdict=SIM_PASS`，`claims_e4_pass=false`，`auto_interrupts=0`）。AEC 关闭（`--aec off`，`health=UNAVAILABLE`），两入口各 20 次 3 kHz/250 ms/幅度 0.9 近端夹具脉冲，随后显式停止：

| 入口 | 窗口数 | 声学夹具确证 | 门控 `AEC_UNAVAILABLE` 窗口 | 窗口内打断 | engine auto_stops | 显式停止静音延迟（≤250 ms） | 账本恒等 | 结论（仿真） |
|---|---|---|---|---|---|---|---|---|
| Web 控制台 HTTP（`POST /api/stop`） | 20 | 20/20（512 帧 ≥−56 dBFS，峰值 −0.92） | 20/20 | 0 | 0 | 99.285 ms | ok（submitted=1745=written 1544+stale 0+unwritten 201；drain_zero=6） | SIM_PASS |
| 本地 CLI（`stop-cli.ts`） | 20 | 20/20（513 帧 ≥−56 dBFS，峰值 −0.92） | 20/20 | 0 | 0 | 97.436 ms | ok（submitted=1732=written 1531+stale 0+unwritten 201；drain_zero=6） | SIM_PASS |

- 自动打断=0（门控观测全为 `reason=AEC_UNAVAILABLE`、`interrupt=false`，`engine.auto_stops=0`，两会话终态 `SILENT`）；显式停止回执三字段完备、前沿等于账本末行 `end_sample`、fast-drain 静音确认成立。
- 仿真回声确证：两会话 capture 中 4 kHz 播放音持续存在（web 1538/1557 帧、cli 1530/1546 帧 `tone_dbfs>=-52`，中位 −34.63 dBFS），故不是无回声恒真环境。

## 007-008 结果


汇总：`evidence/p6/sim-007-008.json`（`verdict=SIM_PASS`，`claims_e4_pass=false`，30/30 trials ok，`low/mid/high = 10/10/10`，全部检查项通过）。

| 指标 | 样本 | min | p50 | p95 | max | 冻结阈值 | 仿真结论 |
|---|---|---|---|---|---|---|---|
| TEST-BRG-007 Stop Accepted（sent→accepted，同一单调时钟） | 30 | 0.548 ms | **0.923 ms** | **0.975 ms** | 0.991 ms | p95 ≤ 50 ms | SIM_PASS（达线） |
| TEST-BRG-008 Physical Silence（accepted→外部回采静音确认，−54.0 dBFS 保持 5 帧） | 30 | 65.581 ms | **82.613 ms** | **104.427 ms** | 105.115 ms | p95 ≤ 250 ms | SIM_PASS（达线） |
| 008 静音 onset（accepted→首帧低于阈值，披露用） | 30 | 25.605 ms | 42.611 ms | 64.455 ms | 65.130 ms | — | — |

- 每档水位（low/mid/high prime=40/110/195 帧）各 10 次；分档 008 静音延迟范围：low 66.463–97.301 ms、mid 65.747–105.115 ms、high 65.581–104.812 ms。
- 回执完备性 100%（30/30 回执三字段 + 前沿=账本末行 `end_sample`）、账本恒等违例 0、`written_frames=账本行数`、独立重算静音点与 harness 一致、tone-present 前置成立（`pre_stop_tone_max_dbfs=-34.63`，≥−52）。
- 说明：008 的绝对数值包含 `module-loopback`（latency_msec=5）与数字回路的缓冲延迟，**只作 E3 仿真口径**，不得与物理 HDA 外放/回采的 E4 静音延迟混比。

## smoke 标定


汇总：`evidence/p6/sim-smoke.json`（`verdict=SIM_INFO`，`claims_pass=false`；calibration-only，不计分，不进验收表）。

| trial | prime 水位 | ready tone dBFS | pre-stop tone max dBFS | 静音后 quiet frames / max dBFS | 观测裕量（≥−54 线） |
|---|---|---|---|---|---|
| smoke-low | 40 | −34.63 | −34.63 | 11 / −120.0 | 85.37 dB（tone_present 相对 −52 裕量 17.37 dB；quiet 相对 −54 裕量 66 dB） |
| smoke-mid | 110 | −34.63 | −34.63 | 11 / −120.0 | 同上 |
| smoke-high | 195 | −34.63 | −34.63 | 11 / −120.0 | 同上 |

- 仿真路径衰减效果：`playback_tone_level=0.225`（正式 0.9 × 0.25）使 capture 4 kHz Goertzel 中位 −34.63 dBFS，高于 `tone_present_dbfs=-52.0` 17.37 dB；cutoff 后数字零底噪为 −120.0 dBFS（harness 测量下限），远低于 `external_loopback_threshold_dbfs=-54.0`。
- smoke 仅用于确认数字回路电平裕量与静音可辨，不修改 freeze；正式设备冻结仍以 `evidence/p6/brg-e4-freeze.json` 为准。

## 仿真语料


- 生成器：`scripts/acceptance/zh-barge-sim-gen.ts`（v1.0.0，seed=20261227）；持久盘根 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/`（不入 git，禁 `/tmp`）。
- 产出 **40 takes + `takes.json`**（6.6 MB）：`barge-true-01..20` 用**真实 ltvox TTS**（`diis-tts-ltvox-service`，`src/tts` `TtsServiceProvider`，engine=ltvox，voice `ltvox-01`，style=1，48 kHz mono s16le，20 条；最短 800 ms / 最长 2325 ms；样本 RMS 约 −25.3..−23.2 dBFS，非静音）；`barge-nonvoice-01..10` 与 `barge-bg-01..10` 为确定性合成信号（cough/keyboard/cup_clink/door/background_voice/tv，键控 PRNG 从 seed+item id 派生）。`takes.json` 标记 `manifest_kind=simulation`、`simulation=true`、`evidence_level=E3`、`formal_e4=false`、`tts_synthesis_allowed=true`（实际值）、生成器 name/version、seed 与参数。
- 校验命令与结果：

```bash
LTVOX_MODEL_DIR='~/…/ltvox-esp32c3/models' \
  node --experimental-strip-types scripts/acceptance/zh-barge-sim-gen.ts
.venv/bin/python scripts/acceptance/zh-barge-verify.py --simulation \
  --takes "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/takes.json" \
  --audio-root "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim"
```

  `zh-barge-verify.py --simulation` **TOTAL_FAIL 0**（全部 40 条 WAV 头/时长/sha256/bytes/覆盖与 simulation 元数据校验 PASS）；不带 `--simulation` 时拒收（`takes-not-simulation-as-recorded` FAIL），正式 `recorded` / `smoke-synthetic` 规则未被放宽（`tests/python/test_zh_barge_corpus.py` 继续全过）。**本仿真语料仅用于后续仿真场景，不冒充 zh-barge 真人口述实录，不得进入 E4 002/009/010。**

## 隔离与清理


- 脚本仅 `pactl load-module` 自己的 3 个模块（`pb/mic/loopback`）并记录 module id，`trap EXIT`/`INT`/`TERM` 只卸载这 3 个 id；不碰既有他人 `module-null-sink`（536870916）与既有系统节点。
- 每次运行治理快照（`governance/governance.json`，已并入汇总 `governance` 字段）：`default_sink_unchanged=true`、`default_source_unchanged=true`、`device_volumes_unchanged=true`（只读 0.06/0.50 前后一致，`restored_on_drift=false`）、`foreign_modules_unchanged=true`（模块集合前后完全一致）、`residual_own_modules=0`、`residual_sim_nodes=0`、`residual_harness_procs=0`。
- 物理默认 Sink 全程未主动出声（最终状态 SUSPENDED）：harness 流在打开瞬间会被 WirePlumber 策略自动连到默认物理 Sink，relinker 以 ~10 ms 轮询立即断开并改连仿真 sink（`governance/relink.log` 记录 disconnect/link）；近端 `pw-play` 使用 `--target=0` 从不自动连物理 Sink。未写任何持久音频配置、未改任何音量。
- 外部遗留：本记录未触碰/未卸载任何非自建模块；仿真节点与模块退出后零残留。

## 局限与诚实性边界


- **线性数字回路**：`null-sink + module-loopback` 无房间声学、无扬声器/麦克风频响与非线性、无时钟漂移/声学延迟/环境噪声；回声是数字直通（仅按线性等效在源电平施加 −12.04 dB 衰减），不能代表物理外放 + 外部回采的真实声学边界。
- **近端为 TTS/合成**：仿真语料 20 条 barge-true 为真实 ltvox TTS（非真人朗读），20 条干扰为合成信号；006 真人口述规则未变（正式 zh-barge 实录仍禁 TTS）。
- **007/008 数值口径**：静音点由仿真 capture monitor 测得，包含数字回路缓冲延迟；阈值与真实冻结一致且未放宽，但这些数字不是 E4 物理静音延迟。
- **样本量与阈值**：沿用冻结样本量（003 每入口 20 次；007/008 30 次）与冻结阈值，无降低强度；仿真只覆盖首批 003/007-008/smoke，001/002/009/010 的仿真驾驶未在本切跑分（E4 仍为 BLOCKED/PLANNED）。
- **E3 不冒充 E4**：本记录不改变 docs/11 / 验收矩阵 / lifecycle/P6/03 的 003/007/008 BLOCKED 状态，也不为 001/002/009/010 产生任何 E4 数字。

## 人工复核位


E3 软件仿真不适用 docs/23 的 E4 负责人听回采签名流程；正式 E4 设备项（003/007/008）仍待负责人时间窗按冻结口径重跑并由负责人本人听回采签名。本位不代签 E4。
