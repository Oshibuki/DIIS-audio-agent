# EV-TTS-010 TEST-TTS-003 Revision（E3 自动化）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [等级声明](#等级声明) · [环境](#环境) · [操作步骤](#操作步骤) · [原始结果](#原始结果) · [判据对照](#判据对照) · [结论](#结论)

## 范围

`TEST-TTS-003`（Revision，`docs/11` §TEST-TTS-003）的 **E3 自动化验收证据记录**：段未提交（未发出任何 `audio`）前发新 revision 时旧 revision 音频提交数=0、已发 `audio` 后 revision 替换拒绝、同号/倒退拒绝、`end()` 关闭提交窗幂等（口径细化见 DEC-P5-003）。本记录由 #68（P5-V13）门禁收尾随 `docs/13` 台账统一登记；功能与断言由 P5-V2（#57，`03305e1`..`60003e6`）交付并经 P5-V3 事件流收敛，评审修复 A/B 未触及 revision 时序语义。

## 等级声明

**E3（CI/开发机自动化测试）**。`docs/11` 对本测试标注环境为 CI/开发机（P5）、`设备测试要求` 为「不要求」；本记录不含任何目标机（E4）数字，亦不用于音质、延迟或声学结论。

## 环境

开发机（Deepin 25 / x86_64），node `--test --experimental-strip-types`，真实路径 `diis-tts-ltvox-service` 子进程 + `FakeTtsEngine`/GateEngine/SilentEngine（确定性交错：满环停写、停在首次 Sink 回调之前）；ctest 为 `diis_tts_tests`。

## 操作步骤

1. ctest `diis_tts_tests` 段队列/revision 六例：`queued_revision_replacement_zeroes_old_snapshot_commits`、`in_flight_revision_replacement_aborts_old_attempt_with_zero_commits`、`revision_window_rejects_same_backwards_and_after_audio`、`replacement_of_a_finished_zero_audio_attempt_requeues_the_snapshot`、`latest_revision_final_flag_decides_the_terminal`、`end_closes_submit_window_and_is_idempotent`。
2. 契约 `tests/contract/tts-conformance.ts` TEST-TTS-003 五例（Mock 与真实服务同一套断言，双路径）：多段排队按到达序串行且各段 `segment_done` 只对应最新 revision、未提交前替换旧修订提交数=0、已发 audio 后 revision+1 拒绝、同号/倒退拒绝、`end()` 关闭提交窗幂等。
3. 契约 `tests/contract/tts-real-service.test.ts` 真实裸控制面五例（`TEST-TTS-003 真实：…`）与满环停写下 revision 窗口、`tts.stats` 计数线上核验（`active_attempt_id` 单调、旧 attempt 中止零提交）。

## 原始结果

| 运行 | 命令 | 结果 |
|---|---|---|
| P5-V2 交付（#57） | `ctest --test-dir build/native -R diis_tts_tests` | `diis_tts_tests` **30/30 pass** |
| P5-V2 交付（#57） | `node --test --experimental-strip-types tests/contract/*.test.ts` | TEST-TTS-003 双路径五例 + 真实侧五例全过（该轮全套 104 例中 98 pass/6 skip） |
| #68 全量回归复跑（`fdca642`，2026-12-26） | `npm run test:native:model-services` | ctest **12/12**；`diis_tts_tests` **46 例 0 失败**（含上述 6 例） |
| #68 全量回归复跑（`fdca642`，2026-12-26） | `npm run test:contract` | **126 tests：120 pass / 6 skipped / 0 fail**（skip 为目标机 opt-in，与本判据无关；含 TEST-TTS-003 全部用例） |

## 判据对照

`docs/11` 量化通过条件：「旧 revision 提交数=0（未发出 audio 前才允许替换，已发 audio 后改 revision 拒绝）」——逐例满足：未提交窗口内旧 revision 环提交与事件提交均为 0（ctest 断言 `synthesis_abort_attempt_count`/零提交终态 + 契约 stats 计数复核）；已发 `audio` 后 `speak` reject `INVALID_ARGUMENT` 且原 segment 不受影响；同号/倒退 revision 拒绝；`end()` 关闭提交窗后重复 `end` 幂等、新段拒绝。

## 结论

**TEST-TTS-003：PASS（E3）**。证据等级与 `docs/11` 判据环境一致，无 E4 数字混入；矩阵、`docs/11`、`docs/13` 台账与本记录互引。
