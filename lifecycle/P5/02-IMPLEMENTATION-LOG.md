# P5 TTS Provider — Implementation Log

> 文档版本 0.3.0 ｜ 状态：Planned ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [记录](#记录)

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
| 相关 Commit | N/A |

## 记录

P5 进行中：V1（#56）已完成并本地合入 `p5/tts-provider`（E3 口径，不含真引擎/播放）。

| 日期 | 任务 | 文件 | 原因 | 影响 | Commit |
|---|---|---|---|---|---|
| 2026-12-26 | P5-V1 TTS 服务骨架、Fake 引擎与单段流式 PCM 闭环（#56） | `native/services/tts-ltvox/`、`src/tts/`、`tests/contract/tts-*.ts`、`examples/tts-demo.ts`、`scripts/demo/tts-e2e.sh`、`package.json`、`native/CMakeLists.txt` | 纵向切片打通 spawn→握手→tts.open/tts.ring→单段 tts.speak→audio_ready/segment_done→memfd PCM 消费→close 回收全链路；`DIIS_BUILD_LTVOX_TTS` 默认 OFF，Fake 引擎 CI 零上游依赖 | ctest `diis_tts_tests` 13 例；`tests/contract` 全套 71 pass/3 skip，Mock 与真实子进程共用 `tts-conformance.ts` 同一套断言（E3）；`npm run demo:tts` 可用；`npm run check` TOTAL_FAIL 0 | 7c78679 |

### P5-V1 偏差与决策

1. **能力声明以实现为准**：`output_formats` 本切片仅声明并协商 `16000/1/s16le`（服务端与客户端双侧拒绝其他格式，`UNSUPPORTED`/`retryable:false`）。24k/48k 随重采样切片与服务端窗 sinc 出口同提交扩容 `docs/20` §能力声明口径的完整表，不虚报。
2. **`tts.end`/`tts.cancel` 控制面消息本切片显式拒绝**（`UNSUPPORTED: … later P5 slice`）；TS 客户端 `end()` 与 Mock 契约对齐（关闭事件流），`cancel()` 走本地停止派发+子进程回收。docs/20 消息表的完整 drain/upstream-abort 语义属后续工单；段状态位（`segment_started_`、`SessionState` 全五态 + CLOSED）与事件发射点（`emit()`/`run_segment()` 终态分支、sink 非零返回 -15 通路）已为其预留。
3. **单段纪律**：首段完成/在途后再次 `speak` 返回 `UNSUPPORTED`（段队列属后续切片）；`revision` 窗口校验预留（本切片仅校验 `revision>=1`/非空/标签拦截）。
4. **数据面无丢失实现**：服务写环前检查 `write_pos-read_pos<capacity`，满则 1 ms 轮询暂停（检查停止位可中断）并计 `ring_backpressure_count`，绝不覆盖未读槽（ctest 断言 `dropped()==0` 且逐帧字节有序完整）；`read_pos` 仅由 TS 客户端推进。
5. **Mock 唯一语义修正落点**：`mock-tts.ts` 仅将无条件 `segment_done` push 包进 `if (s.final)`；迟到旧 epoch 注入（验证 fencing，非终态唯一）保持无条件，与 issue-55 §Mock 对齐口径一致。既有 `con-001/con-007/fault-injection` 均传 `final:true`，零 re-pin。
6. **`voice.rate!==1.0` 客户端侧 `UNSUPPORTED`**（DEC-P5-001 口径）；`[01]/[02]/[03]` 声线标签双侧拦截（TS 正则 reject `INVALID_ARGUMENT`，服务兜底同样拒绝）。
7. **`DIIS_BUILD_LTVOX_TTS=ON` 本切片行为**：完成 `LTVOX_UPSTREAM_DIR`（cache 变量或环境变量）+ pin `811d669b07eebcf96c9ad2b72fa022823eeef1c5` + `models/u16`/`speech16.lex` + `main/engine/` 干净的 CMake 强校验后仍只构建 Fake 骨架（`--engine ltvox` 运行期给出可操作拒启信息），LtVoxEngine TU 由真引擎工单落地；开关 ON 且无 `LTVOX_UPSTREAM_DIR` 时 configure FATAL_ERROR（工单 Acceptance 第 8 条）。
