# EV-BRG-001 TEST-BRG-001 Pure Echo E4（目标机）—— PLANNED

> 文档版本 0.1.0 ｜ 状态：Planned ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [判据与口径](#判据与口径) · [冻结与仪器](#冻结与仪器) · [已备交付](#已备交付) · [执行结果](#执行结果) · [重跑前提与命令](#重跑前提与命令) · [人工复核位](#人工复核位)

## 范围


工单 #79（P6-V10）`TEST-BRG-001`（E4，目标设备）：外放、AEC 收敛条件下仅播放、无人说话，误打断 ≤1 次/10 min（docs/11 Proposed 值已冻结）。docs/23 口径：**3×10 min 三轮独立记账**，每轮独立起进程/账本/观测记录，轮间不结转；每轮统计 `interrupt=true` 事件数与 `BargeInReason` 分布，逐轮判定 ≤1 次/10 min，不跨轮平均。

**结论：NOT RUN**。Phase A 只交付测量驱动、统计判定、阈值/样本量冻结与 E3 合成数据单测；**尚未进行任何设备测量，本记录不填任何实测数字**。待负责人设备时间窗（Phase B）按冻结口径实测并回填。

## 判据与口径


- 判据原文（[docs/11](../../docs/11-ACCEPTANCE-TEST-SPECIFICATION.md)）：误打断≤1 次/10 min（Proposed）；预期结果「不打断」。
- 执行口径（[docs/23](../../docs/23-BARGE-IN-TEST-SPECIFICATION.md) TEST-BRG-001 行 + Q7）：3 轮 ×600 s，每轮独立进程、独立账本与观测 JSONL；播放素材登记为 `diis-barge-in-harness` 连续 4 kHz 确定性音（物理默认 Sink + 参考 tee + AEC 路线 A `apm` 真实链路，DEC-P6-009）。
- 判定（[brg_e4_lib.py](../../scripts/acceptance/brg_e4_lib.py) `evaluate_001`）：每轮有效播放 ≥600 s、AEC 在播放开始后 10 s 内收敛并进入 `ARMED`、观测覆盖无缺口（≤500 ms）、账本恒等/游标稠密/无 overflow、全程无捕获断点；轮内若自动打断结束播放段，驱动以新进程重启段续计至 600 s（段内仍独立账本/观测，轮间不结转）；每轮 `interrupt=true` 次数 ≤1 才 PASS。
- E3/E4 分道：本项为 E4；CI 单测只验证分析/判定代码与合成数据分支（E3），不产出任何延迟/误触发数字。

## 冻结与仪器


- 阈值与样本量于 **2026-12-27T00:26:02+08:00** 冻结于 [brg-e4-freeze.json](brg-e4-freeze.json) `v10` 块（DEC-P6-008 / DEC-P6-009，时间戳先于任何 001 正式数据；阈值未放宽）。
- 冻结值：误打断 ≤1 次/10 min；样本 3 轮 ×600 s；AEC=`apm`；`min_near_end_ms=150`；收敛超时 10 s；观测最大间隔 500 ms；外部回采与播放音参数沿用 DEC-P6-005（4 kHz 播放探测、−54.0 dBFS 静音阈值、保持 50 ms）。
- 隐藏配置一致性：`ApmAecConfig` 能量双阈值 −40/−50 dBFS、参考活跃 −45 dBFS/3 帧、`min_converged_frames=50`/`min_erle_db=3.0` 为 DEC-P6-002 冻结默认值，harness 不覆盖。

## 已备交付


- 驱动：`scripts/acceptance/brg-e4-driver.ts --case 001`（3 轮独立进程/目录、READY 需外部回采先观测到播放音、自动打断段内续计、显式停止收尾）；包装与运行隔离：`scripts/acceptance/brg-e4.sh --case 001`（设备空闲门、运行时查询 sink/source、Profile V 路由前后快照/还原、残留核对）。
- 统计与判定：`scripts/acceptance/brg_e4.py --case 001` + `brg_e4_lib.py` `evaluate_001`（独立读取 obs/ledger/stats 复核，不信任驱动计数）；E3 合成数据单测 `tests/python/test_brg_e4_v10_stats.py`（PASS/FAIL 分支：2 次打断、短轮、未收敛、观测缺口、账本断裂）。
- 负责人实录与 Phase B 操作指引：[corpus/README.md](corpus/README.md)（含录音步骤、音量档位、时长、V8 003/007/008 重跑命令与 001/002/009/010 命令）。
- 证据骨架：本文件（无数字；执行后回填实际汇总、人工复核签名与 Evidence ID 台账）。

## 执行结果


**NOT RUN（Phase A）**。无 001 实测数据、无 p50/p95/误打断数字；不得将 E3 合成数据或校准 smoke 记为 001 结果。

## 重跑前提与命令


1. 设备空闲、默认物理 Sink 音量处于可测档（建议 ~5–7%，DIIS 只读不改写；见 [corpus/README.md](corpus/README.md)）；构建 `DIIS_BUILD_PIPEWIRE_BACKEND=ON DIIS_BUILD_AEC=ON` 的 harness（`build/native-brg`）；确认 AEC 路线 A 可用（`npm run aec:check`）。
2. 正式命令（原始产物留持久盘，仅汇总 JSON 入库）：

```bash
scripts/acceptance/brg-e4.sh --case 001 \
  --freeze evidence/p6/brg-e4-freeze.json \
  --out-dir "${XDG_DATA_HOME:-$HOME/.local/share}/diis/evidence/p6/brg-e4/formal-001-<stamp>" \
  --summary-dir evidence/p6/raw/brg-e4/formal-001-<stamp>
```

3. 判定：三轮均有效（每轮 ≥600 s、收敛/观测/账本检查全过）且每轮误打断 ≤1；未达即如实 FAIL、不放宽阈值。负责人人工复核后回填本记录与 `lifecycle/P6/03`。

## 人工复核位


**待负责人复核**（Phase B 实测后）：负责人按 docs/23 对全部 `interrupt=true` 事件听外部回采 WAV 复核（确认真误触发而非测量伪差），其余按 ≥10% 抽听并签名；未签名前不得标 PASS。
