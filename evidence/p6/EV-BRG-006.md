# EV-BRG-006 TEST-BRG-006 Reverse Generation Mismatch（E3 自动化）

> 文档版本 0.1.0 ｜ 状态：Recorded（E3） ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围与判据](#范围与判据) · [等级声明](#等级声明) · [环境与命令](#环境与命令) · [测试用例与结果](#测试用例与结果) · [判据对照](#判据对照) · [结论](#结论)

## 范围与判据


`TEST-BRG-006`（Reverse Generation Mismatch，`docs/11` §TEST-BRG-006，E3/CI）：AEC `reset`（`reverse_generation+1`）后投递旧 `reverse_generation` 证据，**打断=0**，`interrupt=false`、`reason=REVERSE_GENERATION_MISMATCH`；补 generation 过滤行为测试（旧代帧/旧代参考不进账本）。本记录由 #80（P6-V11）门禁收尾随 `docs/13` 台账统一登记；实现与断言由 P6-V1（#70）、P6-V2（#71）、P6-V3（#72）、P6-V7（#76）及 p6/fixa（F1）交付。

## 等级声明


**E3（CI/开发机自动化测试）**。`docs/11` 对本测试标注环境为 CI/开发机（P6）、`设备测试要求` 为「不要求」；本记录不含任何目标机（E4）数字，不冒充 E4。

## 环境与命令


开发机（Deepin 25 / x86_64），CMake/Ninja C++20；默认 `DIIS_BUILD_AEC=OFF`（零 WebRTC/PipeWire 依赖），纯函数门控 + `FakeAecProvider` + 参考 tee/代次过滤 + 引擎组合。

```bash
npm run test:native:model-services   # ctest 21/21 PASS（2026-12-27 全量回归）
build/native/audio-worker/diis_aec_tests
build/native/audio-worker/diis_barge_in_tests
build/native/audio-worker/diis_aec_reference_tests
```

## 测试用例与结果


| 测试二进制 | 用例 | 结果 |
|---|---|---|
| `diis_aec_tests`（9/9 PASS） | `test_brg_006_reverse_generation_mismatch_after_reset`：reset 前证据（`reverse_generation=0`）经 `FakeAecProvider::process` 捕获；`provider.reset("device_change")` 使代次→1；用新代 `ctx.reference_generation=1` 判决旧证据得 `interrupt=false`、`reason=REVERSE_GENERATION_MISMATCH`；直接不匹配（旧 6 vs 当前）同样拒绝 | PASS |
| `diis_barge_in_tests`（15/15 PASS） | `e2e_reverse_generation_matches_reference_and_reset_invalidates_evidence`：reset 前 `reverse_generation` 与 `referenceGeneration()` 一致且证据合法；`resetAec("device_change")` 后旧观测经 `decideBargeIn` 得 `REVERSE_GENERATION_MISMATCH`；新播放代次在 gen-2 参考写出前为 `REFERENCE_GAP`、写出后证据携带 gen 2 并可重新武装 | PASS |
| `diis_barge_in_tests`（15/15 PASS） | `e2e_provider_stale_reverse_generation_is_refused_as_mismatch`（p6/fixa F1）：引擎 `observation.reverse_generation` 取 provider 证据代次，provider 返回旧代次 0 → `interrupt=false`、`reason=REVERSE_GENERATION_MISMATCH`、不自动打断；证据刷新到当前代次后恢复 | PASS |
| `diis_aec_reference_tests`（7/7 PASS） | 代次推进/队列旧代作废（`invalidated_frames`）/stale 写出拒收（`stale_writeout_frames`）、样本级对齐与账本逐行一致 | PASS |
| `diis_aec_pw_probe_tests`（10/10 PASS） | 路线 B 适配器 reset 代次递增与旧代参考拒收（`stale_reference_frames`） | PASS |

全量回归（2026-12-27，#80）：`npm run test:native` 18/18 PASS；`npm run test:native:model-services` 21/21 PASS；`DIIS_BUILD_PIPEWIRE_BACKEND=ON DIIS_BUILD_AEC=ON` 临时构建 `ctest` 19/19 PASS（含 `diis_aec_apm_tests` reset 旧代作废）；`npm run check` TOTAL_FAIL 0。

## 判据对照


`docs/11` 量化通过条件「打断=0」；`docs/23` 口径「断言 `interrupt=false`、reason=REVERSE_GENERATION_MISMATCH；补 generation 过滤行为测试（旧代帧不进账本）」——门控纯函数、Fake AEC、引擎组合三层均断言拒绝与对应 reason；代次过滤/旧代参考队列作废/stale 写出行拒收由参考 tee 单测覆盖，无旧代进账本。判据满足。

## 结论


**TEST-BRG-006：PASS（E3）**。证据等级与 `docs/11` 判据环境一致，无 E4 数字混入；矩阵、`docs/11`、`docs/13` 台账与本记录互引。
