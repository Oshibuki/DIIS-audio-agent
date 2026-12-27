# EV-BRG-005 TEST-BRG-005 Near-end Unknown（E3 自动化）

> 文档版本 0.1.0 ｜ 状态：Recorded（E3） ｜ 更新：2026-12-27 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围与判据](#范围与判据) · [等级声明](#等级声明) · [环境与命令](#环境与命令) · [测试用例与结果](#测试用例与结果) · [判据对照](#判据对照) · [结论](#结论)

## 范围与判据


`TEST-BRG-005`（Near-end Unknown，`docs/11` §TEST-BRG-005，E3/CI）：构造 `AecObservation{near_end:"UNKNOWN"}`（其余字段合法）调用门控，**打断=0**，`interrupt=false`、`reason=NEAR_END_UNKNOWN`；同时覆盖 `health=UNAVAILABLE` 的拒绝路径（`reason=AEC_UNAVAILABLE`）。本记录由 #80（P6-V11）门禁收尾随 `docs/13` 台账统一登记；实现与断言由 P6-V1（#70）、P6-V7（#76）交付。

## 等级声明


**E3（CI/开发机自动化测试）**。`docs/11` 对本测试标注环境为 CI/开发机（P6）、`设备测试要求` 为「不要求」；本记录不含任何目标机（E4）数字，不冒充 E4。

## 环境与命令


开发机（Deepin 25 / x86_64），CMake/Ninja C++20；默认 `DIIS_BUILD_AEC=OFF`（零 WebRTC/PipeWire 依赖），纯函数门控 + `FakeAecProvider` 表驱动。

```bash
npm run test:native:model-services   # ctest 21/21 PASS（2026-12-27 全量回归）
build/native/audio-worker/diis_aec_tests
build/native/audio-worker/diis_barge_in_tests
```

## 测试用例与结果


| 测试二进制 | 用例 | 结果 |
|---|---|---|
| `diis_aec_tests`（9/9 PASS） | `test_brg_005_unavailable_and_unknown_near_end_reject`：`health=UNAVAILABLE` → `interrupt=false`、`reason=AEC_UNAVAILABLE`；`near_end=UNKNOWN` → `interrupt=false`、`reason=NEAR_END_UNKNOWN`；经 `FakeAecProvider::process` 路径同样拒绝 | PASS |
| `diis_aec_tests`（9/9 PASS） | `barge_in_gate_table_drives_all_nine_reasons`（九枚举全表，含 `NEAR_END_UNKNOWN`/`AEC_UNAVAILABLE` 行拒绝）、`gate_picks_the_first_failing_reason_in_table_order`（多条件同时失败时 fail-closed 顺序） | PASS |
| `diis_barge_in_tests`（15/15 PASS） | `near_end_dual_source_fusion_is_conservative`（provider `UNKNOWN` 永不提升、两源不一致判 `UNKNOWN`）、`observation_five_fields_and_energy_fusion_paths`（`UNKNOWN` 融合路径） | PASS |
| `diis_barge_in_tests`（15/15 PASS） | `e2e_fake_aec_unavailable_blocks_auto_interrupt_and_explicit_stop_works`：AEC `UNAVAILABLE` 全程 `interrupt=false`、`auto_stops=0`，显式停止仍有效 | PASS |

全量回归（2026-12-27，#80）：`npm run test:native` 18/18 PASS；`npm run test:native:model-services` 21/21 PASS；`DIIS_BUILD_PIPEWIRE_BACKEND=ON DIIS_BUILD_AEC=ON` 临时构建 `ctest` 19/19 PASS；`npm run check` TOTAL_FAIL 0。

## 判据对照


`docs/11` 量化通过条件「打断=0」；`docs/23` 口径「断言 `interrupt=false`、reason=NEAR_END_UNKNOWN」——纯函数全表与 e2e 双路径断言 `interrupt=false`、对应 reason 精确匹配，且 `AEC_UNAVAILABLE` 路径同样零自动打断、显式停止可用。判据满足。

## 结论


**TEST-BRG-005：PASS（E3）**。证据等级与 `docs/11` 判据环境一致，无 E4 数字混入；矩阵、`docs/11`、`docs/13` 台账与本记录互引。
