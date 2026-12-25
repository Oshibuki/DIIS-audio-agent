# P4 ASR Provider — Next Phase Handoff

> 文档版本 0.4.2 ｜ 状态：已通过（人工批准，2026-12-26） ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[元数据](#元数据) · [交接给 P5 与 P6](#交接给-p5-与-p6)

## 元数据

| 字段 | 值 |
|---|---|
| 项目版本 | 0.3.0 |
| 阶段编号 | P4 |
| 创建日期 | 2026-12-25 |
| 最后更新时间 | 2026-12-25 |
| 执行者 | OpenHands AI / WorkBuddy AI（P4 ASR Provider 实施执行者，V0–V11） |
| 关联任务 | P4.1; P4.2; P4.3; P4.4 |
| 关联 ADR | 见 [ADR 索引](../../adr/ADR-INDEX.md)，含 [ADR-019](../../adr/ADR-019-ASR-SERVICE-PROCESS-AND-DATA-PLANE.md) |
| 关联测试 | TEST-ASR-001, TEST-ASR-002, TEST-ASR-003, TEST-ASR-004, TEST-ASR-005, TEST-ASR-006, TEST-ASR-007, TEST-ASR-008, TEST-ASR-009 |
| 相关 Commit | V0–V10 见 [02-IMPLEMENTATION-LOG.md](02-IMPLEMENTATION-LOG.md)；V11（#53）本切片本地 commit |

## 交接给 P5 与 P6

状态：**交接已生效**——`lifecycle/P4/05-PHASE-ACCEPTANCE.md` 已于 2026-12-26 获项目负责人人工签字批准，P4 门禁放行；P5 需先出自身规格并独立门禁签字，P6 入口要求 P4 与 P5 均签字通过。

| 项 | 内容 |
|---|---|
| 已完成 | P4.1–P4.4 全量：`diis-asr-service` 独立进程（UDS 控制面 `0700` + memfd 数据面、48 kHz/2ch→16 kHz 下混与带限 FIR 重采样、会话状态机 IDLE/PRIMED/CLAIMED/FINALIZING/CLOSED、2 s 预滚 `prime`、`claim` 归属、`release`/`reset`/`close` 幂等、epoch/generation 隔离、背压与不连续传播、finalize 3 s 超时与引擎崩溃单次退避重连）；`IAsrEngine` 接缝与 `SherpaOnlineEngine`（`--engine sherpa`，`bilingual-zh-en-int8` 流式 Zipformer，endpoint 规则 + finalize 双轨终态唯一）；`src/asr/` TS 客户端与 `registerAsrServiceProvider()` Registry 入口；四子集语料清单与 `asr_e4_run.sh`/`asr_e4_report.py`/`asr_e4_tests.py`/`asr_normalize.py`/`asr_metrics.py`/`asr_paraformer_compare.py`/`sherpa-service-check.sh` 工具链；`EV-ASR-001/002/005..008/010..020` 证据；`TEST-ASR-001..009` 全部 PASS（E4 001/002/003/004/009 + E3 005–008）；第二候选对比与 OQ-12 ASR 侧结论 |
| 未完成与已知问题 | **P4 已获 2026-12-26 人工签字通过**（P5 仍需先出规格并独立门禁签字，P6 入口要求 P4 与 P5 均签字）；OQ-12 整体仍 Open（ASR 侧已给结论，TTS 侧留 P5）；RK-11 保持 Open（`zh-num`/`zh-mix` 仅 LtVox 合成来源、14M Zipformer 基线权重未下载、未复现 kit ADR-0002 的 13.57%/32.11%）；RK-14 保持 Open（依赖位于本机 pub-cache，换机须重建）；RK-18（物理 USB 未覆盖）与 RK-19（Genshin 语料仅本机非商业评测）保持 Open；`ProviderCapabilities.resource_profile.expected_rss_mb` 保持 `null`（PSS 实测值仅记录报告：2 线程稳态 ≈113.4 MiB，未填入能力声明）；`zh-num`/`zh-mix` 存在 `digits="hanzi"` 与逐字母英文输出的计分口径交互诊断（DEC-P4-017，是否修订归一化规则待项目负责人决定）；`EV-ASR-010` 自测不产 CER；`TEST-ASR-004` 模型首字准确率观察值 0.600 低于原字面 95% 线 |
| 下阶段输入 | P2 冻结契约 `schemas/diis-v0.3.schema.ts`（`ASRProvider`/`ASRSession`/`AsrEvent`/`SampleRange`，P4 零改动）与 5 个冻结 JSON Schema；P4 服务端 `native/services/asr/`（`diis-asr-service`/`diis-asr-harness`/`diis-asr-offline`、`sherpa/SherpaOnnxPrebuilt.cmake`）与 TS 客户端 `src/asr/`（`index.ts`、`provider.ts`、`client.ts`、`session.ts`）；`docs/18` ASR Provider 设计、`docs/19` 中文 ASR 测试规范、`docs/05` 状态机、`adr/ADR-019`；E4 证据 `evidence/asr/EV-ASR-010..020.md`；四子集清单 `evidence/asr/corpus/`；风险管理 `lifecycle/P0/RISK-REGISTER.md`（RK-11/14/18/19） |
| 更新清单 | 签字同步完成：`docs/10` P4 验收结果与状态行；`README.md`、`docs/14`、`AGENTS.md` 的状态行同步为「P0–P4 已通过；P5 待开工（需先出规格并独立门禁签字）；P6–P13 未开始」；`docs/11` 九项结果与 Evidence ID 已回填；`tests/acceptance-test-matrix.md` P3/P4 行已回填；`docs/13` Evidence Ledger 登记 `EV-ASR-001..020`、OQ-12 记录已更新；`docs/18`/`docs/19` 最终对齐；`docs/00-DOCUMENT-INDEX.md` 与 `traceability/DOCUMENT-TRACEABILITY.md` 由 `finalize.py` 重建 |

P5/P6 实施提示（源自 P4 实现）：

1. **ASR 接口已冻结，P5 不要改公开类型**：对外仍以 `schemas/diis-v0.3.schema.ts` 的 `ASRProvider`/`ASRSession`/`AsrEvent`/`SampleRange` 为准；`src/asr/` 的 `registerAsrServiceProvider(registry, options)` 是生产 composition root 的唯一注册入口（provider_id 默认 `asr-local`，可用 `providerId` 覆盖），`ProviderCapabilities` 如实声明 `streaming: "yes"`、`partial_results: "yes"`、`languages: ["zh-CN","en"]`、`location: "local"`；`expected_rss_mb` 仍为 `null`（如 P6/P12 需要，另行决定是否回填，不要临时改动契约）。
2. **服务进程与配置**：`diis-asr-service --socket PATH [--engine fake|sherpa] [--model-dir DIR] [--num-threads N] [--partial-interval-samples N] [--disable-endpoint] [--rule1-trailing-silence S] [--rule2-trailing-silence S] [--rule3-utterance-length S]`；`num_threads` 默认 2（可配 1–64），endpoint 阈值默认 rule1=2.4 s / rule2=1.2 s / rule3=20 s；socket 父目录必须 `0700` 否则服务拒绝启动；模型目录禁 `/tmp`（`init` 与服务启动均拒绝）；`DIIS_BUILD_SHERPA_ASR` 默认 OFF，沙箱与 CI 不依赖 sherpa。
3. **单一 sherpa/ORT ABI 是硬约束**：`native/services/asr/sherpa/SherpaOnnxPrebuilt.cmake` 用 `-Wl,--disable-new-dtags` 写入指向 `DIIS_SHERPA_LIB_DIR` 的 `DT_RPATH`（默认 `${HOME}/.pub-cache/hosted/pub.dev/sherpa_onnx_linux-1.13.8/linux/x64`）；不得用 `LD_LIBRARY_PATH` 混链或改成动态搜索（系统 ORT 1.21 会取代随附 1.28.2）。改该模块需重跑 `scripts/acceptance/sherpa-service-check.sh` 的 `/proc/<pid>/maps` 核验。
4. **终态语义（P6 直接消费 `AsrEvent`，务必按此实现）**：每个进入终态的 utterance 终态事件（`final` 或 `error`）恰好一个，二者不并存；正常路径由 `SherpaOnlineEngine` endpoint 命中产出 `final` 并回 IDLE，迟到同 `utterance_id` 的 `finalize` 幂等返回 `finalize_ack {status:"final"}` 且不产第二事件；`finalize` 先进入 FINALIZING 时由该路径产出唯一 `final` 或超时 `TIMEOUT` error（3 s±0.5 s，`retryable:true`），不产迟到 `final`；`release` 是显式放弃，不产 terminal；`cancel` 是客户端本地语义、无 `asr.cancel` 控制消息。
5. **AEC/插话（P6）衔接点**：P6 只消费 `AsrEvent`，不需要知道引擎实现；`Explicit Stop Only` 期间 ASR 仍可运行但不得触发自动打断；`prime`/`claim` 由 `AudioSource` 的起声判定驱动；ASR 服务 PSS 单独统计（不计入 ADR-006 的 350 MB 口径），须在 P12 整机观察如实列出。
6. **P5 TTS 可复用的 P4 经验与证件**：E3/E4 分道、`validate.py` 的 `phase-status-sync`/`no-stale-status-phrases`/`no-hardcoded-user-home-paths`/证据台账校验都是门禁必过项；证据记录与 `docs/13` 台账必须同步；`LtVox` 单实例限制（RK-13：同进程多实例串音串状态）在 P5 必须用独立 OS 进程；P5 的测试集与语料不要与 ASR 四子集混用；P5 开工前按 `docs/15` 切片收尾清单执行并先出规格/票据。
7. **诚实性边界**：E3 不得冒充 E4；`EV-ASR-020` 非流式候选的二候选 CER 与流式指标不可横比，报告不得据此宣称流式主链路更优；合成语料 CER 不得宣称真人场景准确率；项目整体受 ADR-010 非商业研究边界约束（AISHELL-3 CC BY-NC-ND 4.0），Genshin 语料仅本机非商业评测（RK-19）。
