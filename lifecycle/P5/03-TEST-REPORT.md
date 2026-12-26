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
| 执行者 | P5 实施工单代理（工单逐条记录） |
| 关联任务 | P5.1; P5.2; P5.3; P5.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md) |
| 关联测试 | TEST-TTS-001, TEST-TTS-002, TEST-TTS-003, TEST-TTS-004, TEST-TTS-005, TEST-TTS-006, TEST-TTS-007 |
| 相关 Commit | `03305e1`..`f489b7b`（P5-V2 #57）、`d3a577c`（P5-V6 #61 合并）、`60003e6`（P5-V2 合入 `p5/tts-provider`）、`a5502a6`（P5-V8 #63 E4 跑分与证据） |

## 自动化测试

沙箱 E3 命令：

```bash
npm run test:native:model-services   # C++ 会话/服务测试（ctest 全量）
npm run test:contract                # Mock + 真实 diis-tts-ltvox-service 同一套断言
npm run check                        # typecheck + unit + python + docs/schema
```

当前结果（合并 P5-V2 #57 后复跑）：native `ctest` **12/12**，其中 `diis_tts_tests` **30 例 0 失败**（含段队列/revision 9 例）、`diis_playback_driver_tests` PASS；contract TS 全量 **98 pass / 6 skipped / 0 fail**（6 skipped 为目标机 opt-in 真引擎与播放测试，未设 `DIIS_LTVOX_TTS_TEST=1` 等开关时按设计 SKIP）；unit **10 pass**；python 单测 40 例通过（2 skip）；`scripts/validate.py` **TOTAL_FAIL 0**。

## 设备测试

首包与格式 E4 已执行（P5-V8 #63，一键脚本 `scripts/acceptance/tts-e4-001.sh` / `tts-e4-006.sh`，串行纪律与 Profile V 治理记录随证据落盘）：`TEST-TTS-001` **PASS**（N=30，`first_audio_ms` p50=3.3 ms、p95=5.22 ms，阈值 p95≤1.0 s 跑分前冻结生效，见 DEC-P5-007 与 `evidence/tts/raw/p5-v8-e4/threshold-freeze.json`），`TEST-TTS-006` **PASS**（24k/48k 时长误差均 0.0000%，无变速旁证齐，主观听感留人工复核位），证据为 [EV-TTS-003](../../evidence/tts/EV-TTS-003.md) / [EV-TTS-004](../../evidence/tts/EV-TTS-004.md)。其余 E4 项（002/004/005 的 E4 侧复核/007）与人工盲听 MOS 归 #64/#65/#67。`TEST-TTS-003` 按 `docs/11` 判据为 E3 自动化（`设备测试要求 不要求`），不依赖 E4 记录即可判定。

## 结果

| Test ID | 状态 | Evidence ID | 备注 |
|---|---|---|---|
| TEST-TTS-001 | PASS | [EV-TTS-003](../../evidence/tts/EV-TTS-003.md) | E4（P5-V8 #63，目标机全链：真 LtVox + 真实 `src/tts/` 客户端逐段 speak + 事件流→harness 物理默认 Sink 实播）；N=30（frozen corpus `base` 全量，P8 标准用法 `segment_id`+`revision:1`+`final:true`），`first_audio_ms` p50=3.3 ms、p95=5.22 ms（min 2.25/max 5.58）≤ 冻结阈值 1.0 s；30/30 `segment_done`、零 error、环/播放 dropped=0、underrun=0、前沿违例 0；口径：speak→首个非空 audio 事件、测量时引擎空闲起步、转发经内存队列与 1× 播放节奏解耦 |
| TEST-TTS-002 | NOT RUN | N/A | |
| TEST-TTS-003 | PASS | E3 自动化（ctest + 契约，不新建证据文件，判据明细见备注） | ctest `diis_tts_tests` 30/30（`queued_revision_replacement_zeroes_old_snapshot_commits`、`in_flight_revision_replacement_aborts_old_attempt_with_zero_commits`、`revision_window_rejects_same_backwards_and_after_audio`、`replacement_of_a_finished_zero_audio_attempt_requeues_the_snapshot`、`latest_revision_final_flag_decides_the_terminal`、`end_closes_submit_window_and_is_idempotent`）+ 契约 `tests/contract/tts-conformance.ts` TEST-TTS-003 五例（Mock 与真实服务同一套断言）+ `tests/contract/tts-real-service.test.ts` 真实裸控制面满环停写下 revision 窗口与 stats 计数；判据满足：未提交窗口内旧 revision 提交数=0、已发 audio 后改 revision 拒绝且原 segment 不受影响、同号/倒退 revision 拒绝、`end()` 关闭提交窗幂等。`docs/11` 结果状态与 `tests/acceptance-test-matrix.md` 状态列的正式回填需随 `evidence/tts/` 证据记录与 `docs/13` 台账行同批产出（#63/#64/#65 判据记录 + #68 P5-V13 门禁收尾），本行不冒充该回填 |
| TEST-TTS-004 | NOT RUN | N/A | |
| TEST-TTS-005 | NOT RUN | N/A | |
| TEST-TTS-006 | PASS | [EV-TTS-004](../../evidence/tts/EV-TTS-004.md) | E4（P5-V8 #63）；24k/48k 各一例协商（每事件格式断言违例 0）+ 服务出口重采样 + harness `--rate` 匹配实播；vs 同文本 16k 基准时长误差 0.0000%/0.0000%（≤1%，`ceil(N16·L/M)` 公式精确命中；引擎确定性探针 sha256 逐字节一致排除跨次抖动）；无变速：包络相关 0.9994/1.0、回采时长比 1.0、参考 ASR 三路转写一致（CER 0.0357 仅可懂度旁证）；无杂音：clipped=0、最长静音 ≤3.7 ms、播放 dropped/underrun=0，主观听感因用户音量 ~5% 只读受限留人工复核位（`#67` 规程） |
| TEST-TTS-007 | NOT RUN | N/A | |
