# EV-BRG-004 TEST-BRG-004 Reference Gap（E3 自动化）

> 文档版本 0.1.0 ｜ 状态：Recorded（E3） ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围与判据](#范围与判据) · [等级声明](#等级声明) · [环境与命令](#环境与命令) · [测试用例与结果](#测试用例与结果) · [判据对照](#判据对照) · [结论](#结论)

## 范围与判据


`TEST-BRG-004`（Reference Gap，`docs/11` §TEST-BRG-004，E3/CI）：注入参考缺口（断流 ≥200 ms 窗口），缺口期投递 NEAR_END 证据调用门控，**自动打断=0**；`interrupt=false`、`reason=REFERENCE_GAP`。本记录由 #80（P6-V11）门禁收尾随 `docs/13` 台账统一登记；实现与断言由 P6-V1（#70）、P6-V2（#71）、P6-V7（#76）及 p6/fixa（S-2）交付。

## 等级声明


**E3（CI/开发机自动化测试）**。`docs/11` 对本测试标注环境为 CI/开发机（P6）、`设备测试要求` 为「不要求」；本记录不含任何目标机（E4）数字，不冒充 E4。与设备项 `TEST-BRG-001..003/007-010` 的状态 token 相互独立。

## 环境与命令


开发机（Deepin 25 / x86_64），CMake/Ninja C++20；默认 `DIIS_BUILD_AEC=OFF`（零 WebRTC/PipeWire 依赖），管道经 `FakeAecProvider` + `ReferenceGapDetector` + `BargeInEngine` 合成帧流驱动。

```bash
npm run test:native:model-services   # ctest 21/21 PASS（2026-12-27 全量回归）
build/native/audio-worker/diis_aec_tests
build/native/audio-worker/diis_barge_in_tests
build/native/audio-worker/diis_aec_reference_tests
```

## 测试用例与结果


| 测试二进制 | 用例 | 结果 |
|---|---|---|
| `diis_aec_tests`（9/9 PASS） | `test_brg_004_reference_gap_rejects_barge_in`：`decideBargeIn` 在其余观测均为满时长 `NEAR_END`、仅 `reference_gap=true` 时 `interrupt=false`、`reason=REFERENCE_GAP`；同观测经 `FakeAecProvider::process` 路径同样被拒 | PASS |
| `diis_barge_in_tests`（15/15 PASS） | `e2e_reference_gap_stays_armed_and_recovers_after_reference_resumes`：写参考断流第 20 帧（200 ms）置 `reference_gap=true`，缺口期持续 `NEAR_END`（`near_end_duration_ms` 递增至 160 ms ≥ `min_duration_ms`）逐帧 `interrupt=false`、`reason=REFERENCE_GAP`、状态保持 `ARMED`、`auto_stops=0`；参考恢复后按 docs/22 经 `resetAec("reference_gap_recovery")`（`reverse_generation+1`）清除规则 4 缺口并以新代参考/证据恢复 | PASS |
| `diis_barge_in_tests`（15/15 PASS） | `e2e_reference_gap_recovery_reset_rate_limited`：gap 恢复 reset 限速 ≤3 次/分钟；超速保持 `reference_gap=true` 抑制自动打断，窗口允许后补 reset | PASS |
| `diis_aec_reference_tests`（7/7 PASS） | `reference_gap_rises_on_write_out_dropout_and_recovers_on_resume`、`reference_gap_default_threshold_is_twenty_frames_and_configurable`（默认 20 帧/200 ms，可配）、`reference_gap_flags_discontinuity_reset_drift_and_skips_idle_windows` | PASS |

全量回归（2026-12-27，#80）：`npm run test:native` 18/18 PASS；`npm run test:native:model-services` 21/21 PASS；`DIIS_BUILD_PIPEWIRE_BACKEND=ON DIIS_BUILD_AEC=ON` 临时构建 `ctest` 19/19 PASS（含 `diis_aec_apm_tests`）；`npm run check` TOTAL_FAIL 0。

## 判据对照


`docs/11` 量化通过条件「自动打断=0」；`docs/23` 口径（DEC-P6-015 实施口径）「断言 `interrupt=false`、reason=REFERENCE_GAP；gap 只由 `observation.reference_gap` 表达，gap 期间 provider 实报 `observation.health` 不强制改变、barge-in 状态机保持 `ARMED`、不调用 `provider.reset()`；gap 消除后经 `reset(reverse_generation+1)`（≤3 次/分钟）恢复，需新参考帧建立就绪」——按 p6/fixa S-2 与 `docs/22` 明确：gap 期间 `observation.health` 取 provider 实报（保持 `CONVERGED`，判决顺序走 `REFERENCE_GAP` 行），barge-in 状态机在 reference gap 下保持 `ARMED` 不进入 `CANDIDATE/STOPPING`，恢复须经 reset（`reverse_generation+1`，≤3 次/分钟）与新参考帧到达重新建立就绪；引擎行为测试逐帧断言 `auto_stops=0`、零 CANDIDATE/STOPPING 迁移、零自动停止。缺口检测默认阈值 20 帧（200 ms）与可配性由单元测试钉死。判据满足。

## 结论


**TEST-BRG-004：PASS（E3）**。证据等级与 `docs/11` 判据环境一致，无 E4 数字混入；矩阵、`docs/11`、`docs/13` 台账与本记录互引。
