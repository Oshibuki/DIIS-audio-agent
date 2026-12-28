# EV-TTS-006 TEST-TTS-004 已提交/已消费播放前沿连续采样 E4 正式跑分（目标机，真引擎实播）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [操作步骤](#操作步骤) · [原始结果](#原始结果) · [结论](#结论)

## 范围

工单 #64（P5-V9）`TEST-TTS-004`（E4，目标设备）正式跑分记录：真 LtVox 引擎 + 真实 `src/tts/` 客户端连续 `speak()` 三段中文（P8 标准用法），事件流经长度前缀管道喂 `diis_tts_playback_harness` 在物理默认 Sink 实播；播放全程由 harness **native 播放驱动统计接缝**（`FrontierMonitor.sample`，主循环 ~5 ms 节奏）对（`submitted_samples` 已提交前沿, `consumed_samples` 已消费前沿）连续采样，并经 `--frontier-log` 将**每一次采样**的 `(t_ms, submitted, consumed, staged_frames, violations)` 导出为 JSONL——采样非终值推算、非人工估算。判定（`docs/21` §Submitted Frontier / `docs/11` 冻结文本）：

- 已消费 ≤ 已提交（前沿不越已 stage 边界）；
- 两者各自单调不减；
- 违例 = 0（native 计数器判定 + 对导出采样逐行独立复核一致）。

不包含：`TEST-TTS-002` 缓冲判据（同批 [EV-TTS-005](EV-TTS-005.md)）、005/007（归 #65）、P7 交付账本语义（`docs/20` §与后续阶段的衔接边界：本用例只验前沿单调且不超已 stage）。E3/Fake 数字零混入。

## 环境

与 [EV-TTS-005](EV-TTS-005.md) 同一目标机、同一 `build/native-ltvox` 全 ON 构建与上游 pin 复核；测试文本 `base` 子集 `tts-base-007/008/009`（`corpus_sha256 f490f03b…d47d1a7c` 同清单）；声线 `ltvox-01`、`style 1`、epoch 2、16k/mono/s16le 协商。跑前串行/负载快照 loadavg 2.29/2.15/2.31（[raw/preflight-004.txt](raw/p5-v9-e4/preflight-004.txt)）、路由快照与 trap 治理同 #63/#64 纪律（[raw/route-before-004-wpctl.txt](raw/p5-v9-e4/route-before-004-wpctl.txt)）。

## 操作步骤

一键复现：

```bash
scripts/acceptance/tts-e4-004.sh
```

driver 行为：起真引擎 session + harness 实例（`--frontier-log` 开启）→ 逐段 speak 并等待各自 `segment_done`（三段的合成-播放交叠期正覆盖前沿推进的全部形态：陡增、被 200 帧水位封顶、慢于消费追平、段间收敛与 EOF 后排空）→ EOF 自然播完排空。verdict 脚本做双路复核：

1. **native 接缝判定**：harness 终值 `frontier_samples` / `frontier_violations`；
2. **逐行机器复核**：重放 `frontier-frontier.jsonl` 全部采样行，独立断言每行 `consumed ≤ submitted`、相邻行两前沿不减、行数与 `frontier_samples` 精确相等（证连续采样全量落盘）、末行前沿与 stats 终值一致；再以逐帧输出账本 `ledger-frontier.jsonl` 交叉锁定 stage 边界——账本行首尾相接（`start_{i+1}=end_i`）、行数=已输出帧数、`end` 累计总和 = `consumed_samples`、末行 `end_sample` ≤ 已 stage 边界 `submitted_samples`。

## 原始结果

判定汇总（[raw/EV-TTS-006-verdict.json](raw/p5-v9-e4/EV-TTS-006-verdict.json)，13 项 checks 全真；驱动明细 [raw/EV-TTS-006-driver.json](raw/p5-v9-e4/EV-TTS-006-driver.json)）：

| 指标 | 值 |
|---|---|
| 采样次数（harness 计数 = 导出行数，精确相等） | **2,518** |
| 采样跨度 / 节奏 | 12.814 s / **5.097 ms** 均值 |
| native `frontier_violations` | **0** |
| 逐行独立复核违例（消费越界 + 前沿倒退） | **0** |
| 终值前沿 | `submitted_samples` = `consumed_samples` = **720,600**（=15.0125 s @48k 每声道） |
| 账本 | 1,502 行、首尾相接、`Σ(end−start)`=720,600=consumed、末行 end ≤ 已 stage 边界（恰好收敛于 720,600） |
| 运行上下文 | 252 chunks / 3 段各 1 次 `segment_done`、零 error、`ring_dropped`=0、播放期 `underrun`=0、`peak_staged`=200、exit `eof` 正常排空 |

- 采样覆盖形态：合成陡增期（首 20 ms 即 39,840 样本入 stage、消费 0，见 `frontier-frontier.jsonl` 行 2——已消费 ≤ 已提交恒成立）、水位封顶期（staged 恒 200、submitted 阶梯式被门控放行）、段间与 EOF 后消费追平期（两前沿收敛于同一终值，无倒挂、无倒退）。
- 首包旁证（不作判据）：三段 `first_audio_ms` 4.93/5.08/3.19 ms，与 EV-TTS-003 冻结判据量级一致。
- 治理：默认路由跑前后一致（[raw/route-before-004-after.txt](raw/p5-v9-e4/route-before-004-after.txt)）、自建播放节点残留 0；未触碰 Sink 60 持久配置、Source 61、null-sink 73；无 sudo；事件时间线与采样/账本 JSONL 入库、无二进制媒体入 git。

## 结论

`TEST-TTS-004`（E4）**PASS**：真链路播放全程 2,518 次连续采样（native 驱动统计接缝导出，非人工估算）中「已消费 ≤ 已提交、两者单调不减、不越已 stage 边界」违例 **0**，且逐行复核与 harness 原生计数器、逐帧输出账本三路互证一致。矩阵与 `docs/11` 状态同步回填。
