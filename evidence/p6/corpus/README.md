# zh-barge 语料实录与 P6 设备时间窗操作指引

> 文档版本 0.1.1 ｜ 状态：Draft ｜ 更新：2026-12-27 ｜ [索引](../../../docs/00-DOCUMENT-INDEX.md)

**目录**：[给负责人的实录指引（可直接转述）](#给负责人的实录指引可直接转述) · [录音条件与音量要求](#录音条件与音量要求) · [实录步骤](#实录步骤) · [010 声级计登记](#010-声级计登记) · [校验与 Phase B 实测顺序](#校验与-phase-b-实测顺序) · [软件仿真语料（zh-barge-sim，E3，非 E4）](#软件仿真语料zh-barge-sime3非-e4) · [时效与清理](#时效与清理)

## 给负责人的实录指引（可直接转述）


1. 确认默认输出是物理 HDA 外放（`pactl get-default-sink` = `alsa_output.pci-0000_03_00.6.analog-stereo`）、默认输入是 HDA 麦克风，设备空闲、无其他录音/播放；默认 Sink 音量调到**可测档 ~5–7%**并保持全程不变（只读确认 `wpctl get-volume @DEFAULT_AUDIO_SINK@`；DIIS 不改音量、不写持久配置）。
2. 根目录固定持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge`（禁 `/tmp`）；WAV 留持久盘不入 git，`takes.json` 自动累计，可断点续录。
   - **播放侧 TTS PCM（DEC-P6-010，非实录语料）**：001/002/009/010 的「远端播放」素材由 `brg-e4-driver.ts` 调用 P5 `src/tts/` 真实 `diis-tts-ltvox-service`（`ltvox` 引擎，禁 Fake）按冻结文本清单 `v10.tts_playback.text_manifest` 实时合成为 48 kHz mono s16le PCM（句间 200 ms 静音），缓存在持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/brg-playback-tts/`（不入 git）。运行 001/002/009/010 前需具备真实 ltvox 服务二进制（`build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service` 或 `--tts-service-bin`）与模型目录（`LTVOX_MODEL_DIR` / `${XDG_CACHE_HOME:-$HOME/.cache}/diis/ltvox-esp32c3/models` 或 `--tts-model-dir`）；模型目录与二进制路径均按可移植口径展开（`~`、`${HOME}`、`${DIIS_ROOT}`，相对模型目录以 `DIIS_ROOT` 为基准），推荐写法 `LTVOX_MODEL_DIR='~/…/ltvox-esp32c3/models'` 或 `--tts-model-dir '~/…/ltvox-esp32c3/models'`；**硬编码用户家目录绝对路径与 `/tmp` 均被预检/provider 拒绝**（修复 P6 遗留：预检与 provider 同口径，不再出现「绝对路径被 provider 拒、`~/` 漏过预检」）。正式数据前先确认 `brg-e4-driver.ts --case 001 --help` 与驱动启动日志能合成 PCM（`playback_material_artifact` 记录 sha256/manifest_sha256），失败即中止不造数。近端插话/干扰素材仍必须真人实录（禁用 TTS）。
3. 基础 40 条：`barge-true` 20 条真人朗读（`--volume medium --distance 0.8` 起，同批同房间同采集链路）；`barge-nonvoice` 10 条 + `barge-bg` 10 条按提示制造/播放（`--distance 1.0`）。每条约 5–10 秒，约 10–15 分钟。
4. 002 补足 30 takes（同批真人声）：`barge-true` 20 条各补 `take02`（约 4 分钟）+ `barge-true-01..10` 补 `take03`（约 2 分钟）。
5. 010 矩阵 60 takes：10 句（`barge-true-01,03,05,08,10,12,13,15,17,20`）× 6 条件（low/medium/high 音量 × 0.5m/2.0m 距离）各录一遍，约 12–15 分钟；同时用声级计记录 6 条件 dB SPL 写入 `<root>/010-spl.json`（格式见下）。
6. 合计约 130 条 WAV、录音净时长约 30–40 分钟；不要用 TTS 合成替代人声，宁可重录（脚本会拒绝空/过短录音）。
7. 录完跑：`npm run eval:zh-barge:verify -- --takes "<root>/takes.json" --audio-root "<root>"`，必须 `TOTAL_FAIL 0`。
8. Phase B 实测（同一时间窗、串行）：先 003/007/008 重跑（约 10 分钟；4 kHz 为仪器探针）→ 001（3×10 min，TTS 播放素材 + 宽频 RMS READY）→ 002（50 次）→ 010（60 格）→ 009（≥2 h，独占）；具体命令见下节。TTS 轮如需校准宽频 RMS 基线/READY/静音裕量，须在正式数据前完成并登记新 DEC（时间戳先于正式数据），阈值与样本量不放宽。
9. 原始产物只留持久盘；报告只提交小型汇总 JSON；负责人按 docs/23 听回采 WAV 复核漏检/误打断并签名，脚本不代签。
10. 任何语料条数/子集/环境或阈值调整必须先登记 `DEC-P6`（时间戳先于正式数据）；正式跑分后不放宽阈值，未达如实 FAIL。

## 录音条件与音量要求


- **物理条件**（docs/23）：目标机物理 HDA 外放 `alsa_output.pci-0000_03_00.6.analog-stereo` 与 HDA 采集 `alsa_input.pci-0000_03_00.6.analog-stereo`；同批、同房间、同采集链路、相邻时间窗；真人口述，`tts_synthesis_allowed=false`；录音设备/摆位/距离/音量档登记在 `takes.json`。
- **持久盘根**：`${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge/`（默认；脚本拒绝 `/tmp` 根）；文件名 `<subset>-<NN>-<take>.wav`，清单 `takes.json`。
- **音量档（实测同步要求）**：默认物理 Sink 用户音量须处于可测档，目标 ~5–7%（V8 观测：7% 时外部回采 4 kHz 探测约 −48 dBFS、环境底噪约 −61 dBFS；1% 时 −60.65 dBFS 与底噪不可分导致 V8 BLOCKED）。**DIIS 不调音量、不写持久音频配置**；由负责人手动设置并全程保持不变，中途不漂移。若音量档与 `evidence/p6/brg-e4-freeze.json` 标定条件（0.03）明显不同，先跑 `scripts/acceptance/brg-e4.sh --case smoke` 确认 4 kHz 探测/底噪/静音点裕量，必要时登记新 `DEC-P6` 更新 freeze（时间戳必须早于正式数据）。
- **004/005/006 不在此窗口**：它们为 E3/CI 自动化；本指引只覆盖 E4 设备项与语料实录。

## 实录步骤


以下命令在仓库根目录执行；`<root>` 指持久盘根。公共会话参数（请按实际填写，且 002/009/010 使用同一 `batch_id`）：

```bash
ROOT="${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge"
SESSION_ARGS=(--operator "<姓名>" --room "<房间>" --microphone "HDA analog-stereo"
  --placement "<麦克风摆位>" --batch-id "zh-barge-<日期>-01")
```

1. 基础 40 条（20 真插话 + 10 非语音 + 10 背景人声/电视；约 10–15 分钟）：

```bash
npm run eval:zh-barge:record -- --subset barge-true --take take01 \
  --volume medium --distance 0.8 "${SESSION_ARGS[@]}"
npm run eval:zh-barge:record -- --subset barge-nonvoice --subset barge-bg --take take01 \
  --distance 1.0 "${SESSION_ARGS[@]}"
```

交互式为每条提示朗读/制造：按 Enter 开始、完成按 Enter 结束（无 tty 时按 `--duration-ms` 固定时长）。`barge-true` 是真人朗读 `barge-true-01..20` 文本；`barge-nonvoice`/`barge-bg` 按 `cue` 制造（咳嗽/键盘/杯碰/门声；背景人声/电视循环）。

2. TEST-BRG-002 补足 30 takes（同批真人声，共 50 次；约 6–8 分钟）：

```bash
npm run eval:zh-barge:record -- --subset barge-true --take take02 \
  --volume medium --distance 0.8 "${SESSION_ARGS[@]}"
npm run eval:zh-barge:record -- --subset barge-true --take take03 \
  --only barge-true-01 --only barge-true-02 --only barge-true-03 --only barge-true-04 \
  --only barge-true-05 --only barge-true-06 --only barge-true-07 --only barge-true-08 \
  --only barge-true-09 --only barge-true-10 \
  --volume medium --distance 0.8 "${SESSION_ARGS[@]}"
```

3. TEST-BRG-010 矩阵 60 takes（10 句 × 3 音量 × 2 距离；约 12–15 分钟）：10 句为 `barge-true-01,03,05,08,10,12,13,15,17,20`；每条命令录 10 句，`--volume low|medium|high` 与 `--distance 0.5|2.0` 组合 6 次，`--take` 固定用以下名称：

```bash
ONLY_ARGS=(--only barge-true-01 --only barge-true-03 --only barge-true-05 --only barge-true-08 \
  --only barge-true-10 --only barge-true-12 --only barge-true-13 --only barge-true-15 \
  --only barge-true-17 --only barge-true-20)
for cond in "low 0.5 low-0p5" "low 2.0 low-2" "medium 0.5 med-0p5" "medium 2.0 med-2" \
            "high 0.5 high-0p5" "high 2.0 high-2"; do
  set -- $cond
  npm run eval:zh-barge:record -- --subset barge-true --take "$3" \
    --volume "$1" --distance "$2" "${ONLY_ARGS[@]}" "${SESSION_ARGS[@]}"
done
```

> 低/中/高三档由朗读人音量或录音条件控制；距离为朗读人嘴部到 HDA 麦克风的距离（摆位登记）。每档录制时用声级计在麦克风位置附近读取近似 dB SPL，填入下节 `010-spl.json`。

## 010 声级计登记


在 `<root>/010-spl.json` 写入 6 条件声级计读数（dB SPL；条件键与冻结 `v10.samples["BRG-010"].conditions` 一致）：

```json
{
  "conditions": [
    {"volume": "low", "distance_m": 0.5, "spl_db": 52.0},
    {"volume": "low", "distance_m": 2.0, "spl_db": 46.0},
    {"volume": "medium", "distance_m": 0.5, "spl_db": 58.0},
    {"volume": "medium", "distance_m": 2.0, "spl_db": 52.0},
    {"volume": "high", "distance_m": 0.5, "spl_db": 64.0},
    {"volume": "high", "distance_m": 2.0, "spl_db": 58.0}
  ]
}
```

以上数值仅为格式示例，以负责人实测记录为准；缺少任一条件时 010 报告判不完整。

## 校验与 Phase B 实测顺序


1. 语料校验（应 `TOTAL_FAIL 0`）：

```bash
npm run eval:zh-barge:verify -- --takes "$ROOT/takes.json" --audio-root "$ROOT"
```

2. 构建与 AEC 可用性（只在持久盘 prefix，不 sudo、不写系统配置）：

```bash
npm run aec:check
cmake -S native -B build/native-brg -G Ninja -DDIIS_BUILD_PIPEWIRE_BACKEND=ON -DDIIS_BUILD_AEC=ON \
  && cmake --build build/native-brg
```

3. Phase B 实测顺序（同一时间窗、串行、设备独占；`<stamp>` 用实际时间）：

```bash
# ① V8 三项重跑：003 → 007-008（约 10 分钟）
scripts/acceptance/brg-e4.sh --case 003 \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-003-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-003-<stamp> --freeze evidence/p6/brg-e4-freeze.json
scripts/acceptance/brg-e4.sh --case 007-008 \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-007-008-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-007-008-<stamp> --freeze evidence/p6/brg-e4-freeze.json
# ② 001 纯回声 3×10 min（约 32 分钟）
scripts/acceptance/brg-e4.sh --case 001 \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-001-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-001-<stamp> --freeze evidence/p6/brg-e4-freeze.json
# ③ 002 50 次真插话（约 10–15 分钟）
scripts/acceptance/brg-e4.sh --case 002 --corpus-root "$ROOT" --takes "$ROOT/takes.json" \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-002-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-002-<stamp> --freeze evidence/p6/brg-e4-freeze.json
# ④ 010 60 格矩阵（约 10–15 分钟）
scripts/acceptance/brg-e4.sh --case 010 --corpus-root "$ROOT" --takes "$ROOT/takes.json" \
  --spl-json "$ROOT/010-spl.json" \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-010-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-010-<stamp> --freeze evidence/p6/brg-e4-freeze.json
# ⑤ 009 ≥2 h 连续播放 + 干扰循环（独占 ≥2 h；磁盘 ~2 GB）
scripts/acceptance/brg-e4.sh --case 009 --corpus-root "$ROOT" --takes "$ROOT/takes.json" \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-009-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-009-<stamp> --freeze evidence/p6/brg-e4-freeze.json
```

- 脚本自带设备空闲门（发现 echo-cancel 模块/其他 harness/录音进程即拒绝，exit 3）、运行时查询默认 sink/source、Profile V 前后快照与路由还原、残留核对；`--case all` 会按 003→007-008→001→002→010→009 串行执行（预计 ~3–3.5 小时）。
- 汇总 JSON 位于 `--summary-dir`，原始产物（WAV/JSONL/账本/观测）只在 `--out-dir` 持久盘；**音频与原始产物不入 git**。
- 各 `EV-BRG-*.md` 的「人工复核位」由负责人听回采 WAV 后本人录入签名；未签名前不得标 PASS。

## 软件仿真语料（zh-barge-sim，E3，非 E4）


负责人 2026-12-27 裁决（**DEC-P6-013**）「实际录制不便，用软件模拟」：软件仿真使用独立语料根，**不替代下方真人实录、不进入 E4 002/009/010、不是 E4 证据**；正式 `recorded` 语料规则（物理 HDA、真人朗读、`tts_synthesis_allowed=false`、`synthetic=false`）零放宽。

- **持久盘根**：`${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/`（禁 `/tmp`，音频不入 git）；文件名仍为 `<subset>-<NN>-take01.wav`，清单 `takes.json`。
- **生成器**：`scripts/acceptance/zh-barge-sim-gen.ts`（`npm run eval:zh-barge:sim-gen`）。`barge-true` 20 条用**真实 ltvox TTS**（`build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service`，engine=`ltvox`，`voice=ltvox-01`，`style=1`，48 kHz mono s16le）合成；`barge-nonvoice` 10 条与 `barge-bg` 10 条用确定性合成信号（seed=20261227，按类别生成咳嗽/键盘/杯碰/门声与低电平背景人声/电视）。模型目录用 `LTVOX_MODEL_DIR`（可移植写法，如 `~/…/ltvox-esp32c3/models`）或默认 `${XDG_CACHE_HOME:-$HOME/.cache}/diis/ltvox-esp32c3/models`；硬编码家目录与 `/tmp` 仍被拒。输出 `takes.json` 共 130 takes（40 take01：20 `barge-true` 真实 ltvox TTS + 10 `barge-nonvoice` + 10 `barge-bg`；002 的 30 补 take：`take02` 20 + `take03` 前 10，为 `take01` PCM 仿真副本；010 的 60 条件 take：10 句×6 条件 `take01` PCM 确定性 dB 缩放）及同目录 `010-spl-sim.json`（仿真等效 dB SPL，非声级计实测）。

```bash
# 可移植写法：LTVOX_MODEL_DIR 环境变量或 --tts-model-dir（~/…、${HOME}/…）；--tts-service-bin 可显式指定
LTVOX_MODEL_DIR='~/…/ltvox-esp32c3/models' npm run eval:zh-barge:sim-gen -- \
  --tts-service-bin build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service \
  --tts-model-dir '~/…/ltvox-esp32c3/models'
# 默认写 ${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/takes.json
# （130 takes = 40 take01 + 002 的 30 补 take + 010 的 60 条件 take）与同目录 010-spl-sim.json
```

- **清单标注**：`manifest_kind=simulation`，`simulation=true`、`evidence_level=E3`、`formal_e4=false`、`tts_synthesis_allowed=true`（实际值，barge-true 为真实 TTS）、`generator.name/version`、`seed` 与 `params`；每个 take `synthetic=true`，`capture` 记录 `operator=software-simulation`、`room=digital-null-sink-loopback`、`microphone=diis-sim-mic null-sink monitor`、`playback_sink=diis-sim-playback`、`capture_source=diis-sim-mic.monitor`。
- **校验（仅 `--simulation` 接受仿真清单；不带该 flag 拒收）**：

```bash
npm run eval:zh-barge:sim-verify -- \
  --takes "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim/takes.json" \
  --audio-root "${XDG_DATA_HOME:-$HOME/.local/share}/diis/corpus/zh-barge-sim"
# 期望 TOTAL_FAIL 0；正式 recorded 语料校验命令不变：
# npm run eval:zh-barge:verify -- --takes "$ROOT/takes.json" --audio-root "$ROOT"
```

- 仿真语料与回路参数/证据见 `docs/23 §软件仿真模式（E3，非 E4）` 与 `evidence/p6/EV-BRG-SIM-001.md`。
- **汇总与执行**：入库 `evidence/p6/sim-*.json` 为精简汇总（保留标量字段与失败检查名，完整 `checks` 随 raw 留持久盘，可用 `scripts/acceptance/brg_e4_trim_sim.py` 重建），顶层 `isolation_ok`/`runner_exit` 反映治理快照；`brg-e4-sim.sh --case all` 在任一 case 非 0 退出时即停（002 `SIM_FAIL` 会阻断后续 010/009），应按 case 逐个执行。

## 时效与清理


- 录音时间窗由项目负责人确认（docs/23 Q2）；实测时间窗独占、串行（RK-12），运行前确认无评估进程/其他播放进程。
- 所有脚本退出路径含 `SIGINT`/`SIGTERM` 清理 harness 与临时 socket；不要手动卸载/加载系统音频模块、不改系统音频配置。
- 语料与原始证据留持久盘；仓库只接收清单、小型汇总 JSON、证据记录与 DEC/lifecycle 回填。
