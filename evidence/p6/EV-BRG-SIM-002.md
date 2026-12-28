# EV-BRG-SIM-002 P6 软件仿真扩展（E3，非 E4）—— TEST-BRG-001 / 002 / 009 / 010

> 文档版本 0.1.0 ｜ 状态：Recorded（E3 软件仿真，非 E4） ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[结论与等级](#结论与等级) · [裁决与冻结](#裁决与冻结) · [仿真回路与实现修复](#仿真回路与实现修复) · [仿真语料与 SPL](#仿真语料与-spl) · [命令（可复现）](#命令可复现) · [001 结果](#001-结果) · [002 结果](#002-结果) · [010 结果](#010-结果) · [009 结果](#009-结果) · [外部环境事件与治理](#外部环境事件与治理) · [局限与诚实性边界](#局限与诚实性边界) · [人工复核位](#人工复核位)

## 结论与等级

**结论：E3 软件仿真（受控数字声学回路），不是 E4 目标机实测。** 本记录在 DEC-P6-013 仿真回路与 DEC-P6-014 扩展上，对 TEST-BRG-001/002/009/010 完成真实仿真跑分；**不改变** docs/11 / 验收矩阵 / `lifecycle/P6/03` 的设备项状态 token：001/002/009/010 保持 **PLANNED / NOT RUN**（仿真不写 PASS，不产生任何 E4 数字）。所有汇总 JSON `evidence/p6/sim-{001,002,009,010}.json` 均带 `env_level="E3-sim"`、`evidence_level="E3"`、`formal_e4=false`、`claims_e4_pass=false`、`claims_pass=false`、`verdict=SIM_PASS/SIM_FAIL`、`verdict_raw` 原样保留；`sim_pass` 仅表示仿真判定，不是 E4 PASS。

- **001（纯回声 3×10 min）**：`SIM_PASS`。三轮各 `600.070 / 600.066 / 600.040 s` 有效播放（合计 1800.176 s），每轮误打断 **0** 次（≤1 次/10 min）；AEC `apm` 收敛 `armed_after_ms = 2188.369 / 2198.049 / 2288.720 ms`（≤10 s），播放窗内采集断点 0、观测最大间隔 29.337 ms（≤500 ms）、账本恒等/游标稠密/overflow=0 全部通过。
- **002（近端语音 50 次）**：`SIM_FAIL`。50/50 检出、漏检 **0**（漏检率 0.0% ≤10%）、全部 trial 有效；检测延迟 min 180.025 / p50 270.706 / **p95 320.932** / max 399.990 ms（冻结线 p95 ≤300 ms；50 次中 8 次 >300 ms）——按冻结阈值如实记 **SIM_FAIL**，**未放宽阈值或样本量**。
- **010（3 音量 × 2 距离 × 10 句 = 60 格，统计报告项）**：`SIM_PASS`（报告完整，`claims_pass=false`）。60/60 格有效，漏检 **1/60**（1.67%，`barge-true-01 low@2.0m`，cell 02）；检出 59 格延迟 min 249.282 / p50 299.997 / p95 449.463 / max 529.326 ms；按音量/距离与逐格结果见下。`spl_conditions` 使用仿真等效 dB SPL（`010-spl-sim.json`，非声级计实测）。
- **009（≥2 h + 干扰循环，统计报告项）**：`SIM_PASS`（报告完整，`verdict_raw=REPORT`，`claims_pass=false`；报告项无 PASS 阈值）。1740/1740 段有效（`discarded_attempts=0`）：有效播放 **7200.609 s**（2.0002 h，≥7200 s），播放窗内采集断点 **0**、`capture_xrun`/`capture_reconnect` **0**、观测最大间隔 ≤67.154 ms（≤500 ms）、每段 `armed_after_ms` 2258.054–4827.295 ms（≤10 s）；干扰循环 2476 clips = **123 个完整 20 条循环** + 1 个部分轮（16 条），20/20 干扰项全覆盖；误打断 **1739 次 / 2.0002 h = 869.4265 次/小时**（全部 `OK`，为干扰非语音/背景语料触发的自动打断；另 1 段显式停止收束）；30 min 分箱（bin1–4 各 1800 s）误打断 429/439/436/435（末段残余 bin5 0.609 s 为 0）。治理：默认路由/外模块集合不变、自有模块/节点/harness 残留 0；测量期间外部将物理默认 Sink 音量 `0.76 → 0.13`（DIIS 只读、未写音量；`device_volumes_unchanged=false`，脚本隔离检查原样非零退出，虚拟回路测量不受影响，详见治理节）。
- **阈值未放宽**：仿真 freeze 继承正式 `evidence/p6/brg-e4-freeze.json` 的 `v10`（阈值/仪器/样本量），`brg_e4_sim_lib.validate_sim_freeze` 增加 `sim-v10-thresholds-samples-not-widened` 与 `sim-formal-freeze-unchanged` 校验并全部 PASS；仿真未修改正式 freeze——正式 freeze 本次仅按 DEC-P6-010（数据前 2026-12-27T00:52:38+08:00）重冻结 v10（新增 `tts_playback` 与能量/缺口调参字段），阈值/样本量未放宽。
- **外部环境事件**：测量期间物理默认设备音量被本机外部手动调整（非 DIIS；脚本/驱动全程只读、不调音量、不写持久音频配置）：sink `0.06 → 0.76`（009 运行期间外部 `0.76 → 0.13`，source 0.27 不变）、source `0.50 → 0.44 → 0.33`；默认路由与自建外模块集合未变。详见「外部环境事件与治理」。虚拟回路走自建 null-sink/loopback，测量结果不受物理默认音量影响。

## 裁决与冻结

- **DEC-P6-013**（`lifecycle/P6/04`）：负责人 2026-12-27 裁决「实际录制不便，用软件模拟」；仿真证据 E3 级，E4 保持 BLOCKED/PLANNED；仿真专用标定参数单独落 `evidence/p6/brg-e4-sim-freeze.json`（`recorded_at=2026-12-27T08:47:35+08:00`，早于数据）。
- **DEC-P6-014**（`lifecycle/P6/04`，`2026-12-27T09:04:42+08:00`，早于 001/002/009/010 仿真数据）：仿真扩展到 001/002/009/010；正式 `v10` 阈值/样本量/仪器逐项沿用且未放宽（仿真 freeze 通过 `v10_source` 继承正式 freeze 的 `v10`，不复制、不改写）；仿真语料扩至 130 takes；010 使用仿真等效 `010-spl-sim.json`；记录仿真链路的启动/重连/静音等待修复（非阈值改动）。
- **DEC-P6-016**（`lifecycle/P6/04`，`recorded_at=2026-12-27T11:44:00+08:00`，先于 009 续跑数据）：009 阻塞根因更正——两轴评审 F1/D-1 确认主因是引擎单代次 reset 后参考永不复位（不是仿真重连时序；正式 E4 同源路径受影响）；修复 `tryResetAec` 清空参考队列并把 reset 后同代参考重新锚定到新证据 epoch（旧证据仍 `REVERSE_GENERATION_MISMATCH`、限速 ≤3 次/分钟保留）；仿真侧 F2 起播链接门 + 基线门 + 009 无效段淘汰披露（非判据/阈值改动）；按原 freeze 重跑 009 ≥7200 s。
- 冻结校验（TOTAL_FAIL 0）：`sim-schema`、`sim-dec`、`sim-evidence-level-e3`、`sim-frozen-before-data`、`sim-nodes-own-null-sinks`、`sim-loopback-params`、`sim-thresholds-not-widened`、`sim-source-attenuation-equivalence`、`sim-v10-thresholds-samples-not-widened`、`sim-formal-freeze-unchanged`；其中 v10 继承校验值：001 `interruptions_per_10min_max=1`；002 `miss_rate_max=0.1`、`p95_ms_max=300.0`、schedule 50（唯一对）；009 `min_playback_seconds=7200`、`bin_seconds=1800`、`interference_items=20`；010 `cells_total=60`、10 句、6 条件。仿真未修改正式 freeze（其 v10 按 DEC-P6-010 于数据前重冻结，见上；阈值/样本量未放宽）。

## 仿真回路与实现修复

虚拟声学回路与 EV-BRG-SIM-001 相同：自建 `diis-sim-playback` / `diis-sim-mic` null-sink + `module-loopback`（`diis-sim-playback.monitor → diis-sim-mic`，`latency_msec=5`，单位增益）；harness 播放目标 `diis-sim-playback`，capture source `diis-sim-mic.monitor`；近端注入 `pw-play --target=0` + 自有端口 `pw-link` 到 `diis-sim-mic:playback_{FL,FR}`。001/002/009/010 的播放素材为真实 ltvox TTS 合成的冻结文本 PCM（`brg-e4-tts.ts ensureTtsPlaybackPcm`，`playback-c8f776a1a2c42748-ltvox-01-s1.pcm`，2,619,600 B / 27,288 ms，sha256 `4f775649de8bacd1674a5df470198e2409ba4cec6afdada8efc1c29acfd97a6d`；复用持久缓存）。

为让 001/002/009/010 在真实虚拟回路中稳定可测，本次做了以下实现修复（均在正式 E4 同源路径上；不改阈值/判据）：

1. **harness 启动参考空闲（`barge_in_harness.cpp` / `aec_reference_gap.cpp`）**：`sink.start()` 前 `engine.setPlaybackIdle(true)`，起播时 `setPlaybackIdle(false)`，停止接受后 `setPlaybackIdle(true)`；`ReferenceGapDetector` 的 idle 仅由显式 `set_playback_idle(false)` 结束，并清空 pre-idle 参考时间戳/漂移锚点，避免启动时的采集不连续或启动前少量写出的参考帧触发假参考缺口 → `reset(reverse_generation+1)` 后单代次连续播放无参考可用。回归单测 `native/audio-worker/tests/aec_reference_tests.cpp`（7/7）与 `barge_in_engine_tests`（15/15）通过。
2. **播放 sink 启动前不写出（`pipewire_playback_sink.cpp`）**：`pw_stream_connect` 增加 `PW_STREAM_FLAG_INACTIVE`，`start()` 才激活。修复连接后至 `start()` 前约 120 ms 的提前写出（会污染 pre-playback RMS 基线并让 READY 判据偶发失败/提前写入）；`ledger` 首行 `wts_ns` 现在落在 `playback_started_ns` 之后（实测 +1.7..+2.6 ms）。
3. **近端/自有流重连（`brg-e4-sim-relink.py` / `brg-e4-driver.ts`）**：重连器按“断开阶段并行、连接阶段并行”执行，并在输出与采集四路均真正连到仿真节点前保持 2 ms 快轮询（之前仅在 harness 端口存在时退避 100 ms，导致新 harness 的采集流在切到 `diis-sim-mic.monitor` 前短暂缓冲物理默认源环境声）；`relinkPwPlayToSink` 同时支持单声道 `pw-play:output_MONO`（zh-barge WAV 为 mono）扇出链接到 `diis-sim-mic:playback_{FL,FR}` 与立体声 `output_FL/FR`。
4. **连续会话静音确认等待（`brg-e4-driver.ts`）**：001/002/009/010 的 `startContinuousSession` 向 harness 传 `--silence-timeout-ms 6000`，等待自动停止后仍在播放的近端干扰/插话片段结束再确认外部回采静音（最多 ~3 s zh-barge 干扰片段；007/008 prime-stop 仍保留默认 2 s，不改 007/008 测量）。该等待不改变 001/002/009/010 的冻结判据与统计口径。
5. **连续段采集断点口径（`brg_e4_lib.py`）**：`observation-discontinuity-zero` 只统计播放窗 `playback_started_ns..accepted_ns` 内的 `disc` 帧；播放前流初始化/自有流 relink 产生的 `disc` 单独记为 `prestart_disc_frames` 披露，不当作播放中捕获断点；播放窗内断点仍按原样 FAIL（单测覆盖）。
6. **仿真分析分支（`brg_e4_sim_lib.py` / `brg_e4.py` / `brg_e4_lib.py` / `brg-e4-driver.ts`）**：仿真 `evaluate_002/009/010` 只接受 `synthetic=true` 的仿真 take（正式 E4 仍严格要求 `synthetic=false`）；002/009/010 仿真要求 driver `takes_manifest_kind="simulation"`；010 仿真要求 SPL 清单 `simulation=true` 且 `formal_e4=false`；`brg-e4.py --simulation` 用正式 freeze 的 `v10` 替换默认占位（防样本量/阈值回落到空默认值）；E3 汇总统一经 `adapt_simulation_summary` 标记（009/010 报告完整 → `SIM_PASS`，`verdict_raw=REPORT`，`claims_pass=false`）。
7. **根因修复 F1（`barge_in_engine.cpp` / `aec_reference_tap.{h,cpp}`，DEC-P6-016）**：009 s23 阻塞的直接机制是引擎缺陷而非仿真重连时序——`tryResetAec` 把期望参考代次抬到 `max(reference_generation_, playback_generation)+1`，连续播放 `playback_generation` 恒为 1 → 后续参考帧恒为 gen 1，`reference_ready_` 永不复位、`reference_gap` 恒 true；同时 `ApmAecProvider::pushReference` reset 后把 gen 1 参考当 stale 拒收、health 停 DEGRADED/ADAPTING（正式 E4 001/002/009/010 同源路径同样受影响）。修法：`tryResetAec` 调 `AecReferenceTap::purge_queued()` 丢弃 reset 前已入队参考；`processCapture` 把 reset 后取到的同 `playback_generation` 参考帧重新锚定到当前 AEC 证据 epoch（转发 provider、`reference_ready_` 与 `reference_generation_` 判定一致），reset 前旧证据仍以 `REVERSE_GENERATION_MISMATCH` 被拒、reset 限速 ≤3 次/分钟保留。回归：固定 `playback_generation=1` 的 >200 ms 缺口→参考恢复→gap 清除→`reference_ready_` 真→回 `ARMED`→近端再触发自动打断（Fake `diis_barge_in_tests` 16/16、真实 APM `diis_aec_apm_tests` 7/7）、`reference_tap_purge_queued`（`diis_aec_reference_tests` 8/8）；旧证据拒绝与限速用例保留。
8. **仿真辅助修复 F2（起播链接门，DEC-P6-016）**：harness 新增 `--start-gate-file`（仅仿真 driver 传参，默认空=E4 路径不变）；driver 在 `LISTENING` 后轮询 `pw-link -l`，仅当四路自有链接全部落在 `diis-sim-playback`/`diis-sim-mic.monitor` 且无物理 ALSA 外部链接、稳定 100 ms 后才写 gate 放行 `sink.start()`；`brg-e4-sim-relink.py` 与 `brg_e4_sim_lib.sim_links_settled` 使用同口径；播放窗内不再主动 disconnect/link（收敛 s23 的起播窗内 relink `disc` 副因）；harness 仅在 gate 打开后采集 pre-playback RMS 基线，避免 pre-relink 物理默认路由帧污染基线。单测：Python 21 例、TS `tests/unit/brg-e4-sim-links.test.ts` 5 例。
9. **009 无效段淘汰与披露（非判据/非阈值）**：009 driver 用 `validateContinuousAttempt` 按分析器同口径校验每段（播放窗 `disc=0`、观测最大间隔 ≤500 ms、`ARMED` 生成 ≤10 s、账本恒等、interrupt=auto_stop 等）；宿主机调度抖动导致的采集 xrun 等无效段**不计入** `segments`/有效播放/干扰循环序号（回退循环索引，raw 保留在 `segments/sXX`，累计到 `driver.discarded_attempts` 与汇总 `discarded_attempts`；连续 20 段或累计 >500 次淘汰则如实失败停止）；分析器对每个计入段仍执行全部冻结检查。首次续跑尝试 `009-20261227-114538`（471.2 s 有效，未计分）因 s21/s107 播放窗 xrun `disc` 与 s108 pre-relink 基线污染中断，据此加固；正式续跑 raw `009-20261227-120549`。

## 仿真语料与 SPL

- 持久盘根 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/`（不入 git，禁 `/tmp`）；生成器 `scripts/acceptance/zh-barge-sim-gen.ts` v1.0.0 seed=20261227 扩至 **130 takes**（`takes.json` sha256 `78a8901bcd1b1f4bad12728edd73f08a7cb6ad2260487e79fa16e5aa907e5daf`，`manifest_kind=simulation`、`simulation=true`、`evidence_level=E3`、`formal_e4=false`）：
  - 基础 40 take01（20 `barge-true` 真实 ltvox TTS + 10 `barge-nonvoice` + 10 `barge-bg` 确定性合成）；
  - 002 补 30 takes：`barge-true-01..20 take02`（20）+ `barge-true-01..10 take03`（10），均为 `take01` PCM 的仿真副本（无真人重录，manifest 明细 `params.extra_takes` 记录）；
  - 010 矩阵 60 takes：10 句（`barge-true-01,03,05,08,10,12,13,15,17,20`）× 6 条件 `low-0p5|low-2|med-0p5|med-2|high-0p5|high-2`，由对应句 `take01` PCM 做确定性 dB 缩放（音量 low/medium/high = −12/−6/0 dB；距离 0.5 m/2.0 m = 0/−6 dB）。
- 校验：`.venv/bin/python scripts/acceptance/zh-barge-verify.py --simulation --takes "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/takes.json" --audio-root "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim"` → **TOTAL_FAIL 0**（40 项覆盖、130 文件 WAV 头/时长/sha256/bytes、汇总 barge-true 110 / nonvoice 10 / bg 10）；不带 `--simulation` 仍拒收，正式 `recorded` 规则零放宽（`tests/python/test_zh_barge_corpus.py` 全过）。
- 010 SPL：持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/010-spl-sim.json`（sha256 `c6282a84dec6ae460a7bb0d025347b4caad55835b987a46f3cfe69cd47e972c9`），`schema=diis.brg-e4-sim-spl.v1`、`simulation=true`、`evidence_level=E3-sim`、`formal_e4=false`，6 条件等效 dB SPL：low@0.5 m=52.0、low@2.0 m=46.0、medium@0.5 m=58.0、medium@2.0 m=52.0、high@0.5 m=64.0、high@2.0 m=58.0（参考 high@0.5 m=64.0 dB SPL，**非声级计实测**，不是 E4 声级计登记）。

## 命令（可复现）

在仓库根目录（`p6/sim2` worktree；持久盘根 `${XDG_DATA_HOME:-$HOME/.local/share}`，仓库只收小型汇总 `evidence/p6/sim-*.json`，原始 WAV/JSONL/日志在 `diis/corpus/brg-sim/<case>-<stamp>/`）：

```bash
# 构建（纯 CPU；本 worktree 构建产物不入 git）
cmake -S native -B build/native-brg -G Ninja -DDIIS_BUILD_PIPEWIRE_BACKEND=ON -DDIIS_BUILD_AEC=ON \
  && cmake --build build/native-brg --target diis_barge_in_harness
cmake -S native -B build/native-ltvox -G Ninja -DDIIS_BUILD_MODEL_SERVICES=ON -DDIIS_BUILD_LTVOX_TTS=ON \
  && cmake --build build/native-ltvox --target diis-tts-ltvox-service

# 仿真 freeze 继承/未放宽校验（TOTAL_FAIL 0）
.venv/bin/python scripts/acceptance/brg_e4_sim_lib.py \
  --check-freeze evidence/p6/brg-e4-sim-freeze.json --formal evidence/p6/brg-e4-freeze.json

# 仿真语料（130 takes）与仿真等效 SPL
LTVOX_MODEL_DIR='~/…/ltvox-esp32c3/models' \
  node --experimental-strip-types scripts/acceptance/zh-barge-sim-gen.ts \
  --tts-service-bin build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service
.venv/bin/python scripts/acceptance/zh-barge-verify.py --simulation \
  --takes "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/takes.json" \
  --audio-root "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim"

# 四个仿真 case（串行；TTS 模型目录用可移植 ~ 写法；也可 --case all 串行 003→007-008→001→002→010→009）
scripts/acceptance/brg-e4-sim.sh --case 001 --summary-dir evidence/p6 \
  --tts-model-dir '~/WorkBuddy/spaces/2026_12_22_21-18-52/ltvox-personal-voice/source/ltvox-esp32c3/models'
scripts/acceptance/brg-e4-sim.sh --case 002 --summary-dir evidence/p6 \
  --tts-model-dir '~/WorkBuddy/spaces/2026_12_22_21-18-52/ltvox-personal-voice/source/ltvox-esp32c3/models'
scripts/acceptance/brg-e4-sim.sh --case 010 --summary-dir evidence/p6 \
  --tts-model-dir '~/WorkBuddy/spaces/2026_12_22_21-18-52/ltvox-personal-voice/source/ltvox-esp32c3/models'
scripts/acceptance/brg-e4-sim.sh --case 009 --summary-dir evidence/p6 \
  --tts-model-dir '~/WorkBuddy/spaces/2026_12_22_21-18-52/ltvox-personal-voice/source/ltvox-esp32c3/models'

# 等价 npm 入口：npm run eval:brg:sim -- --case <001|002|009|010> --summary-dir evidence/p6 ...
```

- 参数默认：`--corpus-root` = `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim`，`--takes` = `<corpus-root>/takes.json`，`--spl-json`（010）= `<corpus-root>/010-spl-sim.json`，`--tts-service-bin` = `build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service`，`--tts-pcm-dir` = `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/brg-playback-tts`；`--tts-model-dir` 可用 `LTVOX_MODEL_DIR`/参数传入可移植路径（`~/…`、`${HOME}/…`、`${DIIS_ROOT}/…` 由 driver 预检展开，硬编码家目录/`/tmp` 拒绝）。
- 本次 raw 目录 basename：001 `001-20261227-091534`、002 `002-20261227-094543`、010 `010-20261227-100401`（010 首次尝试 `010-20261227-095313` 因启动前写出/重连竞态出现 2 个无效格并已修复重跑，未计入）；009 `009-20261227-120549`（有效结果；前次阻塞记录 `009-20261227-100853` 与未计分续跑尝试 `009-20261227-114538` 保留 raw，不计入结果）。

## 001 结果

汇总：`evidence/p6/sim-001.json`（`verdict=SIM_PASS`、`verdict_raw=PASS`、`claims_e4_pass=false`、`claims_pass=false`）。AEC `apm`，冻结 TTS PCM 连续循环，每轮 600 s、独立账本/观测，3 轮：

| 轮次 | 有效播放 (s) | 误打断次数 | 次/10 min（≤1） | armed_after_ms（≤10000） | 播放窗内 disc | pre-start disc | max_obs_gap_ms（≤500） | converged 帧占比 | 结论（仿真） |
|---|---|---|---|---|---|---|---|---|---|
| 1 | 600.070 | 0 | 0.0 | 2188.369 | 0 | 2 | 29.337 | 0.9964 | SIM_PASS |
| 2 | 600.066 | 0 | 0.0 | 2198.049 | 0 | 1 | 22.964 | 0.9964 | SIM_PASS |
| 3 | 600.040 | 0 | 0.0 | 2288.720 | 0 | 2 | 28.077 | 0.9962 | SIM_PASS |
| 合计 | 1800.176 | 0 | 0.0 | — | 0 | 5 | — | — | **SIM_PASS** |

- 每轮全部检查项（`freeze-recorded-before-formal-data`、`tts-playback-material-frozen`、`tts-playback-artifact`、`brg-001-threshold-not-widened`、`sample-size-3x10min`、`round-count`、`round-{1,2,3}-valid`、`playback-source-tts-pcm`、`ready-rms-criterion`、`stats-aec-apm`、`harness-exit-zero`、`harness-exit-silence-confirmed`、`stop-accepted`、`playback-window-positive`、`loopback-frames-present/wav-present`、`observation-readable/frames-present/gap-within-limit/covers-window/discontinuity-zero`、`aec-converged-armed-within-timeout`、`ledger-readable/cursor-dense/identity/...`、`interrupts-equal-auto-stops`、`engine-auto-stops-matches` 等）全部 PASS；无 `interrupt`/`auto_stop_triggered` 事件；`reason_counts` 仅 `NO_NEAR_END/AEC_NOT_CONVERGED/NEAR_END_UNKNOWN/TOO_SHORT`。
- 回声可证伪：capture 侧 4 kHz 探测为播放 TTS 回声而非静音；AEC 收敛后健康 `CONVERGED`、`reference_gap=false`、`reverse_generation=1`；round 1–3 loopback WAV 分别 115,255,724 / 115,261,484 / 115,257,644 B（sha256 见汇总 `rounds[].segments[0].loopback_wav`）。

## 002 结果

汇总：`evidence/p6/sim-002.json`（`verdict=SIM_FAIL`、`verdict_raw=FAIL`、`claims_e4_pass=false`）。50 次 `barge-true` 语音（20 take01 + 20 take02 + 10 take03，≥5 s 间隔；AEC `apm`，冻结 TTS PCM 循环播放，近端经 `diis-sim-mic` 注入）：

| 指标 | 实测 | 冻结阈值 | 仿真结论 |
|---|---|---|---|
| 试次/有效 | 50 / 50 | 50 | — |
| 检出 / 漏检 | 50 / 0（漏检率 0.0%） | 漏检率 ≤10% | 通过 |
| 检测延迟 p50 | **270.706 ms** | — | — |
| 检测延迟 p95 | **320.932 ms**（min 180.025 / max 399.990；8/50 >300 ms） | p95 ≤300 ms | **FAIL（SIM_FAIL）** |
| 打断触发时间（acoustic onset→interrupt，披露） | p50 419.959 ms / p95 562.001 ms（min 320.009 / max 609.328） | — | 报告 |
| 声学起点可观测 / ARMED+CONVERGED 前置 | 50/50 / 50/50 | — | 通过 |
| 账本恒等/回执/退出静音确认 | 50/50 通过 | — | 通过 |

- 逐 trial 检查（`clip-metadata-valid`（仿真接受 synthetic=true）、`trial-subset-barge-true`、`annotation-timestamps-valid`、`harness-exit-zero`、`pw-play-exit-zero`、`harness-exit-silence-confirmed`、`stop-accepted`、`stats-aec-apm`、`playback-source-tts-pcm`、`ready-rms-criterion`、`loopback-wav-present`、`loopback-frames-present`、`armed-converged-before-stimulus`、`loopback-baseline-present`、`stimulus-acoustically-observed`、`ledger-*`、`auto-stop-count-consistent`）全部 50/50 通过；唯一失败检查为 `detection-p95-le-300ms`（`p95=320.932 <= 300.0`）。
- 检测延迟定义同正式口径：外部回采 10 ms 宽带 RMS 相对起声前 1 s 基线 p50 ≥+3.0 dB 的声学起点 → 首个 `state_after=CANDIDATE` 帧；仿真中近端为真实 ltvox TTS 语料（mono 48 kHz，经 `pw-play --target=0` 自有端口注入 `diis-sim-mic`），**非 E4 真人**。
- 说明：8/50 超过 300 ms 线，按冻结阈值如实 SIM_FAIL；不调整 `min_near_end_ms`、不调阈值、不丢弃慢例。

## 010 结果

汇总：`evidence/p6/sim-010.json`（`verdict=SIM_PASS`、`verdict_raw=REPORT`、`claims_e4_pass=false`、`claims_pass=false`、`report_complete=true`）。60 格（10 句 × 3 音量 × 2 距离；每格 1 次），全部 60 格有效；`spl_conditions` 用仿真等效 `010-spl-sim.json`：

| 音量 | 距离 | 等效 dB SPL | 格数 | 有效 | 检出 | 漏检 | 漏检率 | 延迟 p50 (ms) | 延迟 p95 (ms) |
|---|---|---|---|---|---|---|---|---|---|
| low | 0.5 m | 52.0 | 10 | 10 | 10 | 0 | 0.0% | — | — |
| low | 2.0 m | 46.0 | 10 | 10 | 9 | 1 | 10.0% | — | — |
| medium | 0.5 m | 58.0 | 10 | 10 | 10 | 0 | 0.0% | — | — |
| medium | 2.0 m | 52.0 | 10 | 10 | 10 | 0 | 0.0% | — | — |
| high | 0.5 m | 64.0 | 10 | 10 | 10 | 0 | 0.0% | — | — |
| high | 2.0 m | 58.0 | 10 | 10 | 10 | 0 | 0.0% | — | — |
| **总计** | — | — | **60** | **60** | **59** | **1** | **1.67%** | **299.997** | **449.463** |

- 按音量：low 19/20 检出（漏检 1，5.0%；延迟 n=19，p50 329.317 / p95 457.330 ms）；medium 20/20 检出（漏检 0，0.0%；延迟 n=20，p50 309.929 / p95 450.658 ms）；high 20/20 检出（漏检 0，0.0%；延迟 n=20，p50 280.658 / p95 331.684 ms）。
- 按距离：0.5 m 30/30 检出（漏检 0，0.0%；延迟 n=30，p50 289.327 / p95 412.988 ms）；2.0 m 29/30 检出（漏检 1，3.33%；延迟 n=29，p50 320.002 / p95 450.664 ms）。
- 漏检格：cell 02 `barge-true-01 low@2.0m`（take `low-2`，等效 46.0 dB SPL；`stimulus_observed=true` 但未进入 `CANDIDATE`，`ok=true` 无非有效性失败项，计为漏检）。其余 59 格 `detected=true`、`interrupt_triggered=true`，全部 cell 的 `failed_checks=[]`、账本恒等/回执/静音确认/前置 ARMED 校验通过。
- 逐格矩阵（✓ 延迟 ms / ✗漏）：

| 句 | low@0.5m | low@2.0m | med@0.5m | med@2.0m | high@0.5m | high@2.0m |
|---|---|---|---|---|---|---|
| barge-true-01 | ✓ 349 | ✗漏 | ✓ 269 | ✓ 360 | ✓ 260 | ✓ 281 |
| barge-true-03 | ✓ 449 | ✓ 440 | ✓ 320 | ✓ 451 | ✓ 351 | ✓ 331 |
| barge-true-05 | ✓ 269 | ✓ 329 | ✓ 280 | ✓ 311 | ✓ 269 | ✓ 269 |
| barge-true-08 | ✓ 309 | ✓ 329 | ✓ 289 | ✓ 360 | ✓ 289 | ✓ 300 |
| barge-true-10 | ✓ 300 | ✓ 320 | ✓ 280 | ✓ 289 | ✓ 249 | ✓ 280 |
| barge-true-12 | ✓ 329 | ✓ 340 | ✓ 311 | ✓ 320 | ✓ 300 | ✓ 320 |
| barge-true-13 | ✓ 289 | ✓ 300 | ✓ 271 | ✓ 289 | ✓ 260 | ✓ 260 |
| barge-true-15 | ✓ 269 | ✓ 529 | ✓ 269 | ✓ 289 | ✓ 249 | ✓ 269 |
| barge-true-17 | ✓ 440 | ✓ 429 | ✓ 380 | ✓ 451 | ✓ 280 | ✓ 291 |
| barge-true-20 | ✓ 311 | ✓ 349 | ✓ 309 | ✓ 391 | ✓ 300 | ✓ 300 |

- 010 为统计报告项（`report_only=true`、`pass_threshold=null`），无 PASS 阈值；`SIM_PASS` 仅表示报告完整（60 格有效 + 6 条件 SPL 登记 + 逐格检查通过），`claims_pass=false`、`claims_e4_pass=false`。延迟 p50 约 300 ms、p95 449.463 ms 仅作仿真统计，不可与 002 的 300 ms 阈值（不同任务/不同素材/不同统计口径）混比。

## 009 结果（E3 仿真；统计报告项，报告完整）

汇总：`evidence/p6/sim-009.json`（`verdict=SIM_PASS`、`verdict_raw=REPORT`、`claims_e4_pass=false`、`claims_pass=false`、`report_complete=true`、`env_level=E3-sim`、`evidence_level=E3`、`formal_e4=false`）。AEC `apm`，冻结 TTS PCM 连续循环播放；≥7200 s 有效播放 + 20 条干扰循环（`barge-nonvoice`/`barge-bg` take01，20 条/轮，间隔 2 s；干扰片段经 `pw-play --target=0` 注入 `diis-sim-mic`）。原 freeze 与正式 `v10` 未改（≥7200 s、bin 1800 s、20 项、report-only），阈值/样本量/时长零改动。

| 指标 | 实测 | 冻结口径/判据 | 仿真结论 |
|---|---|---|---|
| 有效播放 | **7200.609 s**（2.0002 h） | ≥7200 s | 通过 |
| 段/有效 | 1740 / 1740（`discarded_attempts=0`，全部段 `ok`） | 所有计入段有效 | 通过 |
| 误打断（自动打断） | **1739 次**（`OK` 全部为干扰触发；1 段显式停止收束） | 统计报告项（无 PASS 阈值） | 报告 |
| 误打断率 | **869.4265 次/小时**（1739 / 2.0002 h） | 统计报告项（无 PASS 阈值） | 报告 |
| 干扰循环 | 2476 clips = **123 个完整 20 条循环** + 1 个部分轮（16 条）；20/20 项全覆盖 | ≥1 轮 + 20 项覆盖 | 通过 |
| 播放窗内采集断点 | **0**（`disc_frames=0`；`prestart_disc_frames=3033` 为流初始化/起播前 relink，披露不计） | 0 | 通过 |
| 采集 xrun / 重连 | 0 / 0（全部 1740 段） | —（披露） | — |
| 观测最大间隔 | ≤**67.154 ms**（各段 min 10.714 / mean 28.056） | ≤500 ms | 通过 |
| AEC 收敛 `armed_after_ms` | min **2258.054** / mean 2404.804 / max **4827.295 ms** | ≤10000 ms | 通过 |
| 账本恒等/游标稠密/overflow=0/退出静音确认 | 全部通过（23/23 顶层检查 PASS） | 全部通过 | 通过 |

30 min 分箱（`bin_seconds=1800`）：

| bin | 区间 (s) | 有效播放 (s) | 误打断次数 | 干扰 clips | 完成循环轮 | 段数 |
|---|---|---|---|---|---|---|
| 1 | 0–1800 | 1800.0 | 429 | 613 | 30 | 430 |
| 2 | 1800–3600 | 1800.0 | 439 | 622 | 31 | 440 |
| 3 | 3600–5400 | 1800.0 | 436 | 621 | 31 | 437 |
| 4 | 5400–7200 | 1800.0 | 435 | 620 | 31 | 436 |
| 5（残余） | 7200–7200.609 | 0.609 | 0 | 0 | 0 | 1 |
| **合计** | — | **7200.609** | **1739** | **2476** | **123 (+1 部分)** | **1740** |

- 顶层 23 项检查全部 PASS（`freeze-recorded-before-formal-data`、`tts-playback-material-frozen`、`tts-playback-artifact`、`brg-009-report-only-no-threshold`、`sample-size-ge-2h-30min-bins`、`segments-present`、`takes-manifest-simulation`、`interference-clips-valid`、`interference-items-all-covered`、`interference-loop-rounds`、`target-seconds-ge-2h`、`total-playback-ge-2h`、`all-segments-valid` 及 10 项 sim freeze 继承/未放宽校验）；`reason_counts`：`OK` 1739、`NO_NEAR_END` 247271、`AEC_NOT_CONVERGED` 416934、`TOO_SHORT` 36001、`NEAR_END_UNKNOWN` 17991（每段起播后约 2.3–4.8 s 的 AEC 收敛期计入播放窗，属分段重启口径）。
- 判据/统计口径：每段独立 harness（自动打断结束并确认静音后退出，driver 启动下一段）；有效播放按各段 `accepted_ns - playback_started_ns` 累加；误打断按观测 `interrupt=true`（与 `auto_stop_triggered`、stats/engine `auto_stops` 一致）计数并折算次数/小时；无效段由 driver 按分析器同口径校验后淘汰重试并披露（本次 `discarded_attempts=0`，未触发淘汰）；分析器对全部 1740 段逐段执行冻结检查并全部通过。前次阻塞记录 `009-20261227-100853`（s23 `disc=true`→`reference_gap`→reset 后不可恢复）经 DEC-P6-016 根因修复后不再复现；首次续跑尝试 `009-20261227-114538`（471.2 s，未计分，xrun `disc` + pre-relink 基线污染）仅用于验证并加固基线门/淘汰重试，不计入本次结果。raw 目录 `009-20261227-120549`（持久盘 2.6 GB，不入 git）。
- 说明：009 为统计报告项（`report_only=true`、`pass_threshold=null`），`SIM_PASS` 仅表示 E3 仿真报告完整（≥7200 s + 干扰循环 + 30 min 分箱 + 全部计入段有效），`claims_pass=false`、`claims_e4_pass=false`；**不是 E4 PASS**，误打断率 869.43 次/小时为受控数字回路的 E3 仿真统计（干扰语料确定性合成），不得与 E4 真人/实录混比。

## 外部环境事件与治理

- **外部物理音量漂移（非 DIIS；本机外部手动调整）**：测量期间只读数观测到默认物理 Sink 用户音量 `0.06 → 0.76`（009 运行期间 `0.76 → 0.13`，source 0.27 不变）、默认物理 Source 音量 `0.50 → 0.44 → 0.33`（010 两次运行中 source 0.44→0.33，sink 0.76 保持；001/002 轮次内前后一致）。DIIS 脚本/驱动/分析器全程**不调用任何音量写入 API、不写持久音频配置**（只读 `wpctl get-volume` 前后快照）；虚拟回路只使用自建 null-sink/loopback，物理音量不属于仿真测量路径。按治理检查原样保留：`010-20261227-100401` 与 `009-20261227-120549` 的 `governance.device_volumes_unchanged=false`（`volume_unchanged=false`，脚本因此隔离检查非零退出、exit 1；驱动/分析均完成并写出汇总）；默认 Sink/Source 路由未变（`default_sink_unchanged=true`、`default_source_unchanged=true`）、外模块集合未变、自有模块/节点/harness 残留=0。
- **001 治理**（`001-20261227-091534`）：默认 Sink/Source 不变、只读音量 0.06/0.50 前后一致（`device_volumes_unchanged=true`）、外模块集合不变、残留 0、`restored_on_drift=false`、`driver_rc=0`。
- **002 治理**（`002-20261227-094543`）：同上，`device_volumes_unchanged=true`、`restored_on_drift=false`、`driver_rc=0`。
- **010 治理**（`010-20261227-100401`）：默认路由不变、外模块集合不变、残留 0、`restored_on_drift=false`、`driver_rc=0`；`device_volumes_unchanged=false` 仅来自上述外部 source 0.44→0.33 漂移。
- **009 治理**（`009-20261227-120549`）：默认路由不变、外模块集合不变、自有模块/节点/harness 残留 0、`restored_on_drift=false`、`driver_rc=0`；`device_volumes_unchanged=false` 仅来自上述外部 sink `0.76 → 0.13` 漂移（脚本隔离检查非零退出，虚拟回路测量不受影响；测量路径只用自建 null-sink/loopback）。`tts_service_bin` 使用同仓另一 worktree 的已构建二进制（PCM 缓存命中，未重新合成；raw `governance/env.txt` 已记录）。
- 脚本仅 `pactl load-module` 自建 3 个模块（null-sink ×2 + loopback）并记录 module id，`trap EXIT/INT/TERM` 只卸载这 3 个 id；不触碰预存外部 null-sink 或系统配置；`brg-e4-sim-relink.py` 只操作自有 `diis_barge_in_harness` 端口；`pw-play` 使用 `--target=0` 且只链接到 `diis-sim-mic`，不自动连物理 Sink。

## 局限与诚实性边界

- **线性数字回路**：`null-sink + module-loopback` 无房间声学、扬声器/麦克风频响与非线性、时钟漂移/环境噪声；回声是数字直通（TTS PCM 不施加额外路径衰减；007/008 的 4 kHz 探针才使用线性等效 `playback_tone_level=0.225`），不能代表物理外放 + 外部回采的真实声学边界。
- **近端素材**：`zh-barge-sim` 的 `barge-true` 是真实 ltvox TTS（非真人朗读），`barge-nonvoice`/`barge-bg` 是确定性合成；002 的 `take02`/`take03` 是 `take01` PCM 仿真副本；010 的 6 条件是 `take01` PCM 的确定性 dB 缩放；010 `spl_db` 是仿真等效值而非声级计读数；结论不得与 E4 真人/实录/声级计口径混比。
- **002 为 SIM_FAIL**：p95 320.932 ms > 300 ms（8/50 慢例），按冻结口径如实记失败，未放宽阈值/样本量；同时披露漏检 0、全部 50 trial 有效。
- **010/009 为统计报告项（无 PASS 阈值）**：汇总 `SIM_PASS` 仅代表仿真报告完整（60/60 格有效 / ≥7200 s + 覆盖 20 条干扰 + 分段统计完整），`claims_pass=false`、`claims_e4_pass=false`，不是 E4 PASS。
- **环境事件**：外部物理音量漂移（见上）只影响只读治理快照的 `volume_unchanged` 字段，不进入虚拟回路测量；009/010 汇总保留该字段为 `false`，不修改检查代码或校验口径。
- **二进制/修复时序**：为排除启动前写入污染 RMS 基线，`PipeWirePlaybackSink` 的 `PW_STREAM_FLAG_INACTIVE` 修复在 010 重跑前加入（010/009 使用修复后二进制）；001/002 在加入该修复前完成，但两轮所有分析检查（含 harness baseline/ready-rms/参考收敛/无播放窗断点）均通过，002 的 p95 超线结论与启动基线无关。其余修复（启动参考空闲、单声道 `pw-play` relink、并行重连、可见播放窗断点口径、连续段 6 s 静音确认等待）在 001/002 前已启用（6 s 等待/并行重连/单声道 relink 自 001 起在 010 前陆续验证；以各 raw `governance/env.txt` 与驱动日志为准）。
- **E3 不冒充 E4**：不改变 docs/11、验收矩阵、`lifecycle/P6/03` 的状态 token（001/002/009/010 仍 PLANNED / NOT RUN）；不产出任何 E4 数字；人工听回采签名不适用。
- **009 结果与统计口径**：009 的 `SIM_PASS` 仅表示 E3 仿真报告完整（1740/1740 有效段、7200.609 s、123 完整干扰循环）；误打断 1739 次 / 2.0002 h = 869.4265 次/小时全部由确定性合成的 `barge-nonvoice`/`barge-bg` 干扰片段触发，不代表真人/真实环境误打断率；`discarded_attempts=0`（淘汰重试机制已启用并披露，但本次安静运行未触发任何淘汰）：每个计入段均通过冻结检查，raw 保留全部段与日志。

## 人工复核位

E3 软件仿真不适用 docs/23 的 E4 负责人听回采签名流程；正式 E4 设备项（001/002/003/007/008/009/010）仍待负责人时间窗按冻结口径重跑并由负责人本人听回采签名。本位不代签 E4。
