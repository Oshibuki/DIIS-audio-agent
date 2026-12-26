# P5 TTS Provider — Test Report

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [自动化测试](#自动化测试) · [设备测试](#设备测试) · [结果](#结果)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P5 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-26 |
| 执行者 | 未指派 |
| 关联任务 | P5.1; P5.2; P5.3; P5.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-TTS-001, TEST-TTS-002, TEST-TTS-003, TEST-TTS-004, TEST-TTS-005, TEST-TTS-006, TEST-TTS-007 |
| 相关 Commit | `03305e1`..`f489b7b`（P5-V2 #57）、`d3a577c`（P5-V6 #61 合并）、`60003e6`（P5-V2 合入 `p5/tts-provider`） |

## 自动化测试

沙箱 E3 命令：

```bash
npm run test:native:model-services   # C++ 会话/服务测试（ctest 全量）
npm run test:contract                # Mock + 真实 diis-tts-ltvox-service 同一套断言
npm run check                        # typecheck + unit + python + docs/schema
```

当前结果（合并 P5-V3 #58 后复跑）：native `ctest` **12/12**，其中 `diis_tts_tests` **39 例 0 失败**（P5-V2 段队列/revision 之外，P5-V3 新增取消与 `-15` 三态 9 例：`cancel_during_synthesis_classifies_minus15_as_cancellation`、`sink_fault_before_cancel_keeps_failed_terminal_unique`、`non_cancel_sink_fault_maps_to_unavailable_and_stops_the_queue`、`revision_abort_surfaces_minus15_without_cancelling_the_session`、`cancel_is_idempotent_and_rejects_re_submission`、`close_is_idempotent_from_every_non_generating_state`、`end_drains_the_queue_then_emits_exactly_one_ended`、`end_on_drained_session_closes_the_stream_once`、`sink_hold_window_pins_inflight_revision_abort`）；contract TS 全量 **109 pass / 6 skipped / 0 fail**（6 skipped 为目标机 opt-in 真引擎与播放测试，未设 `DIIS_LTVOX_TTS_TEST=1` 等开关时按设计 SKIP；P5-V3 新增 11 例：TEST-TTS-005 双路径三例（cancel resolve 后零块零事件、revision 中止不误触发 CANCELLED、end 排空后才关流）、真实侧四例（`-15` 三态各有确定终态、在途 revision 中止复用 `-15` 不进 CANCELLED、客户端 error 竞态、AbortSignal 与 cancel 同路径））；unit **10 pass**；python 单测 40 例通过（2 skip）；`scripts/validate.py` **TOTAL_FAIL 0**。

## 设备测试

听测与首包实测（E4）尚未执行；`evidence/tts/` 现仅落 `EV-TTS-001`（P5-V5 #60 真引擎合成与拒启校验）、`EV-TTS-002`（P5-V7 #62 播放链路自测）两条 E4 记录，两者均标注非 `TEST-TTS-*` 正式判据。`TEST-TTS-003` 按 `docs/11` 判据为 E3 自动化（`设备测试要求 不要求`），不依赖 E4 记录即可判定。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-TTS-001 | NOT RUN | N/A | |
| TEST-TTS-002 | NOT RUN | N/A | |
| TEST-TTS-003 | PASS | E3 自动化：ctest `diis_tts_tests` 30/30（`queued_revision_replacement_zeroes_old_snapshot_commits`、`in_flight_revision_replacement_aborts_old_attempt_with_zero_commits`、`revision_window_rejects_same_backwards_and_after_audio`、`replacement_of_a_finished_zero_audio_attempt_requeues_the_snapshot`、`latest_revision_final_flag_decides_the_terminal`、`end_closes_submit_window_and_is_idempotent`）+ 契约 `tests/contract/tts-conformance.ts` TEST-TTS-003 五例（Mock 与真实服务同一套断言）+ `tests/contract/tts-real-service.test.ts` 真实裸控制面满环停写下 revision 窗口与 stats 计数 | 判据满足：未提交窗口内旧 revision 提交数=0、已发 audio 后改 revision 拒绝且原 segment 不受影响、同号/倒退 revision 拒绝、`end()` 关闭提交窗幂等。`docs/11` 结果状态与 `tests/acceptance-test-matrix.md` 状态列的正式回填需随 `evidence/tts/` 证据记录与 `docs/13` 台账行同批产出（#63/#64/#65 判据记录 + #68 P5-V13 门禁收尾），本行不冒充该回填 |
| TEST-TTS-004 | NOT RUN | N/A | |
| TEST-TTS-005 | PASS | ctest `diis_tts_tests` 39/39（P5-V3 新增取消与 `-15` 三态 9 例，注入停驻使交错确定）；契约 `tts-conformance.ts` 双路径三例（Mock 与真实 `diis-tts-ltvox-service` 子进程同一套断言：cancel resolve 后后续块=0 且后续 TtsEvent=0 并无 UNAVAILABLE、在途 revision 中止不误触发 CANCELLED、end() 排空已接受队列后才关闭事件流） + 真实侧五例（`-15` 三态各有确定终态：cancel 后 / cancel 前一刻 / 非 cancel；在途 revision 中止复用同一个 `-15` 却不进 CANCELLED；客户端非取消 `-15` 上报唯一 error、取消竞态零 error；cancel 回收独占子进程与 0700 临时目录；AbortSignal 与 cancel 同路径且重复触发不抛）；判据记录见 `lifecycle/P5/03-TEST-REPORT.md`，EV 记录与 `docs/13` 台账行随 #68 P5-V13 回填 | 环境 CI/开发机；`设备测试要求` 不要求；正常取消的 `-15` 恒不映射 UNAVAILABLE，非取消 `-15` 恒为唯一 `error{UNAVAILABLE, retryable:true}`（DEC-P5-005） |
| TEST-TTS-006 | NOT RUN | N/A | |
| TEST-TTS-007 | NOT RUN | N/A | |
