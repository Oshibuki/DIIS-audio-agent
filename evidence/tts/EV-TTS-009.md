# EV-TTS-009 TEST-TTS-005 Cancel（E3 自动化）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [等级声明](#等级声明) · [环境](#环境) · [操作步骤](#操作步骤) · [原始结果](#原始结果) · [判据对照](#判据对照) · [结论](#结论)

## 范围

`TEST-TTS-005`（Cancel，`docs/11` §TEST-TTS-005）的 **E3 自动化验收证据记录**：session 级 `cancel()` 后零后续块与零后续 `TtsEvent`、正常取消的上游 `-15` 不映射 `UNAVAILABLE`（DEC-P5-005 补充判据）。本记录由 #68（P5-V13）门禁收尾随 `docs/13` 台账统一登记；功能与断言由 P5-V3（#58，`72ddbbf`..`9c1d8e6`）交付，评审修复 A/B 未触及取消时序语义。

## 等级声明

**E3（CI/开发机自动化测试）**。`docs/11` 对本测试标注环境为 CI/开发机（P5）、`设备测试要求` 为「不要求」；本记录不含任何目标机（E4）数字，亦不用于音质、延迟或声学结论。Fake 引擎/Mock 结果一律标 E3，不冒充 E4。

## 环境

开发机（Deepin 25 / x86_64），node `--test --experimental-strip-types`，真实路径使用 `diis-tts-ltvox-service` 子进程 + `FakeTtsEngine`（CI 默认构建，`DIIS_BUILD_LTVOX_TTS=OFF`，不依赖上游权重与声卡）；ctest 为 `diis_tts_tests`（`build/native`，`-DDIIS_BUILD_MODEL_SERVICES=ON`）。

## 操作步骤

1. ctest `diis_tts_tests`：取消与 `-15` 三态 9 例（P5-V3 落地，注入停驻使交错确定）——`cancel_during_synthesis_classifies_minus15_as_cancellation`、`sink_fault_before_cancel_keeps_failed_terminal_unique`、`non_cancel_sink_fault_maps_to_unavailable_and_stops_the_queue`、`revision_abort_surfaces_minus15_without_cancelling_the_session`、`cancel_is_idempotent_and_rejects_re_submission`、`close_is_idempotent_from_every_non_generating_state`、`end_drains_the_queue_then_emits_exactly_one_ended`、`end_on_drained_session_closes_the_stream_once`、`sink_hold_window_pins_inflight_revision_abort`。
2. 契约 `tests/contract/tts-conformance.ts`（Mock 与真实服务共用同一套断言，双路径各跑一遍）：`TEST-TTS-005` cancel resolve 后后续块=0 且后续 `TtsEvent`=0 并无 `UNAVAILABLE`、在途 revision 中止不误触发 `CANCELLED`、`end()` 排空已接受队列后才关闭事件流，共三例 ×2 路径。
3. 契约 `tests/contract/tts-real-service.test.ts` 真实裸控制面五例：`TEST-TTS-005 真实：合成中 cancel resolve 后零块零事件且无 UNAVAILABLE`、`…段内 revision 中止不误触发 session CANCELLED`、`…AbortSignal 与 cancel 同路径且重复触发不抛`、`…-15 三态各有确定终态（cancel 后 / cancel 前一刻 / 非 cancel）`、`…在途 revision 中止复用同一个 -15 却不进 CANCELLED`；另含 cancel 回收独占子进程与 0700 临时目录、客户端非取消 `-15` 上报唯一 `error{UNAVAILABLE}`/取消竞态零 error 断言。

## 原始结果

| 运行 | 命令 | 结果 |
|---|---|---|
| P5-V3 交付（#58） | `ctest --test-dir build/native -R diis_tts_tests` | `diis_tts_tests` **39/39 pass** |
| P5-V3 交付（#58） | `node --test --experimental-strip-types tests/contract/*.test.ts` | TEST-TTS-005 双路径三例 + 真实侧五例全过 |
| #68 全量回归复跑（`fdca642`，2026-12-26） | `npm run test:native:model-services` | ctest **12/12**；`diis_tts_tests` **46 例 0 失败**（含上述 9 例） |
| #68 全量回归复跑（`fdca642`，2026-12-26） | `npm run test:contract` | **126 tests：120 pass / 6 skipped / 0 fail**（skip 为目标机 opt-in，与本判据无关；含 TEST-TTS-005 全部双路径/真实侧用例） |

## 判据对照

`docs/11` 量化通过条件：「cancel resolve 后后续块与 TtsEvent=0；正常取消 -15 不映射 UNAVAILABLE（DEC-P5-005）」——ctest 与契约断言以上游静默窗口（注入停驻过后的固定窗口内帧数不再增长）为 oracle，逐例满足；非取消 `-15` 恒为唯一 `error{UNAVAILABLE, retryable:true}`（`non_cancel_sink_fault_maps_to_unavailable_and_stops_the_queue` 等），与取消终态互斥。

## 结论

**TEST-TTS-005：PASS（E3）**。证据等级与 `docs/11` 判据环境一致，无 E4 数字混入；矩阵、`docs/11`、`docs/13` 台账与本记录互引。
