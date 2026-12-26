# P6 AEC 与 Barge-in — Test Report

> 文档版本 0.4.0 ｜ 状态：In Progress ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [自动化测试](#自动化测试) · [设备测试](#设备测试) · [P6-V8 阻塞与作废记录](#p6-v8-阻塞与作废记录) · [结果](#结果)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P6 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-27 |
| 执行者 | P6 实施工单代理（切片逐条记录） |
| 关联任务 | P6.1; P6.2; P6.3; P6.4; P6.5 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-BRG-001, TEST-BRG-002, TEST-BRG-003, TEST-BRG-004, TEST-BRG-005, TEST-BRG-006, TEST-BRG-007, TEST-BRG-008, TEST-BRG-009, TEST-BRG-010 |
| 相关 Commit | 见下方结果与 `lifecycle/P6/02-IMPLEMENTATION-LOG.md` |

## 自动化测试

门控单测与录音回放。

- P6-V8（#77）新增 E3：`diis_loopback_monitor_tests` 7/7（`tone_band_dbfs` Hann 窗 Goertzel + 50 ms 静音确认状态机）、`tests/python/test_brg_e4_stats.py` 7/7（007/008 阈值/样本量/回执/账本恒等/独立静音重算 + 003 双入口/夹具/零打断/显式停止，含 FAIL 分支）、`tests/unit/stop-cli.test.ts` 2/2（ADR-013 CLI 显式停止入口）；默认 OFF native 19/19 ctest、`PIPEWIRE_BACKEND=ON DIIS_BUILD_AEC=ON` 17/17 ctest 全过（合并 V4 后计数以复跑为准）。证据 [EV-BRG-HARNESS-001](../../evidence/p6/EV-BRG-HARNESS-001.md)。

## 设备测试

外放实测与外部回采。

- TEST-BRG-003/007/008（#77）目标机 E4 **未取得有效数字 → BLOCKED**；原因与重跑前提见下节与各 Evidence 记录。E3 不冒充 E4。

## P6-V8 阻塞与作废记录


- **阻塞原因（环境）**：默认物理 Sink 用户音量被外部逐步下调（只读观测：23:37 0.07 → 00:07 0.03 → 00:13 0.01；DIIS 全程未改写音量；V4 已卸载 echo-cancel、无竞争进程）。音量 0.01（1%）时，外部 HDA 回采麦克风处 4 kHz 播放探测电平中位数 **−60.65 dBFS**（max −51.78），与静音底噪中位数 **−61.4 dBFS**（max −51.78）不可分：无法在物理边界可证伪地确证「播放中」与「物理静音」，故不造数、按 BLOCKED 收口。主 agent 裁决（2026-12-27）：不批准临时调高默认 Sink 音量；003/007/008 延后至 V10（#79 zh-barge 实录 + 001/002/009/010）负责人时间窗重跑。
- **两次作废尝试（不记分）**：`formal-20261227-000638`（00:06:38，音量 0.07→0.03：003 web 会话在漂移前完成 20/20 声学夹具确证与门控 `AEC_UNAVAILABLE`，cli 会话漂移后夹具确证退化，007/008 `tone_not_observed`；且首版缓冲上限实现有播放抖动，已修复）；`formal-20261227-001304`（00:13:04，音量 0.03→0.01：003 web 20/20，cli `tone_not_observed`，007/008 2 次后中止）。两轮产物仅留持久盘，摘要 `evidence/p6/raw/brg-e4/aborted-attempts.json`；**不产生任何验收数字**。
- **校准（不计分）**：`probe4k-20261227-001234` 在音量 0.03 下：4 kHz 探测 −48.09..−47.22 dBFS、静音底噪 max −60.72 dBFS、stop 静音 onset 103.24..121.36 ms / confirmed 146.02..163.99 ms、账本恒等成立；阈值 −54.0 dBFS / 保持 50 ms 与 007 ≤50 ms、008 ≤250 ms 于 `2026-12-27T00:12:48+08:00` 冻结于 `evidence/p6/brg-e4-freeze.json`（DEC-P6-005 修订 2，先于任何正式数据、未放宽）。证据 `evidence/p6/raw/brg-e4/calibration/`。
- **重跑口径与前提（V10 时间窗）**：设备空闲 + 默认 Sink 音量处于可测档（先跑 calibration smoke；音量档变化须登记新 DEC 更新 freeze，时间戳先于正式数据）+ Profile V 快照/还原；命令 `scripts/acceptance/brg-e4.sh --case all --freeze evidence/p6/brg-e4-freeze.json --out-dir <持久盘> --summary-dir evidence/p6/raw/brg-e4/<run>`；人工复核由负责人本人按 docs/23 抽听签名。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-BRG-001 | NOT RUN | N/A | |
| TEST-BRG-002 | NOT RUN | N/A | |
| TEST-BRG-003 | BLOCKED | — | 环境音量 0.01 外部回采不可分；两次尝试作废不记分；待 V10 时间窗重跑（阻塞记录 EV-BRG-003） |
| TEST-BRG-004 | NOT RUN | N/A | |
| TEST-BRG-005 | NOT RUN | N/A | |
| TEST-BRG-006 | NOT RUN | N/A | |
| TEST-BRG-007 | BLOCKED | — | 同环境阻塞；50 ms 阈值已冻结未放宽；待 V10 时间窗重跑（阻塞记录 EV-BRG-007） |
| TEST-BRG-008 | BLOCKED | — | 同环境阻塞；250 ms 阈值已冻结未放宽；待 V10 时间窗重跑（阻塞记录 EV-BRG-008） |
| TEST-BRG-009 | NOT RUN | N/A | |
| TEST-BRG-010 | NOT RUN | N/A | |
