# Changelog

> 文档版本 0.4.1 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](docs/00-DOCUMENT-INDEX.md)

**目录**：[0.4.0-draft（2026-12-25）](#040-draft2026-12-25) · [0.3.0-draft（2026-12-25）](#030-draft2026-12-25)

## 0.4.0-draft（2026-12-25）

- P4-V7（#48）：目标机真引擎接入 `diis-asr-service` 与 endpoint/finalize 双轨。新增 `SherpaOnlineEngine`（sherpa-onnx 1.13.8 C API 流式 Zipformer，`DIIS_BUILD_SHERPA_ASR=ON` 编译、默认 OFF），共享链接模块 `SherpaOnnxPrebuilt.cmake` 统一 `DT_RPATH` 锁定 pub-cache 单一 sherpa + ORT 1.28.2（selfcheck 与服务共用）；`AsrSession` 支持引擎 endpoint final 回 IDLE、记录 `finalized_utterance_id_` 使迟到 `finalize` 幂等返回且同批后续事件丢弃；服务新增 `--engine sherpa`/`--model-dir`/`--num-threads`（默认 2）/endpoint 阈值参数；新增 `diis-asr-harness`（UDS + memfd 驱动、realtime/offline、终态停推）与 opt-in TS 真引擎契约测试 `asr-sherpa-service.test.ts`（`npm run test:sherpa:target`，CI 默认 SKIP）；`src/asr/` 与公开 Schema 零改动。目标机验收 `sherpa-service-check.sh` 全 PASS，产出 E4 证据 `EV-ASR-010`（不产 CER，正式 `TEST-ASR-001/002/003/004/009` 仍 NOT RUN 待 V9）；修正 `asr_e4_run.sh` 真引擎参数与 `docs/19` 证据编号冲突（`EV-ASR-011..015`/`016..019`）。
- P4-V2（#46）：ASR 会话跨越单句——`prime` 保留最近 2 s（200 帧 / 32000 采样）预滚并在 `claim` 时回灌、claim 归属隔离、`release`/`reset`/`close` 幂等与清理、服务入口 `epoch` 校验与客户端 epoch fencing、ring 满背压与 `discontinuity` 传播（`asr.push` 新增 `epoch`/`backpressure`，partial/final 新增 `discontinuity`）；`src/asr/` 实现 `prime`/`release`/`reset`，`close` 改为优雅关闭以保留响应前事件，`reset` 清空残留队列；Mock 与真实服务共用 TEST-ASR-005/007/008 断言；新增 EV-ASR-005/007/008，更新 docs/11、13、18。

## 0.3.0-draft（2026-12-25）

- P4-V6（#44）：目标机仅补官方 sherpa-onnx v1.13.8 头文件与 Apache-2.0 LICENSE（`native/services/asr/sherpa/include/`，来源与 SHA-256 入档，不重建依赖、不放 `/tmp`）；新增 `DIIS_BUILD_SHERPA_SELFCHECK` 与独立 `diis-sherpa-selfcheck` 二进制（不接入 `diis-asr-service`），`DT_RPATH` 固定链接本机预编译 `libsherpa-onnx-c-api.so` 与随附 ORT 1.28.2、不依赖 `LD_LIBRARY_PATH`；一键校验脚本 `scripts/acceptance/sherpa-selfcheck.sh` 在目标机对本地 `bilingual-zh-en-int8` 流式权重与 5.1 s 短 WAV 输出非空文本，前置证伪 RK-14，产出 E4 证据 EV-ASR-002。
- P4-V1（#45）：新增 `native/services/asr/` 的 `diis-asr-service`（`IAsrEngine` + `FakeAsrEngine`）、48 kHz/2ch→16 kHz 单声道下混/带限 FIR 重采样、UDS 控制面与 memfd 数据面（native `SCM_RIGHTS` + Node `/proc` 附着）、`src/asr/` 的 `ASRProvider`/`ASRSession` 客户端与 Registry 条目；`DIIS_BUILD_MODEL_SERVICES` 改为真实构建开关，新增默认 OFF 的 `DIIS_BUILD_SHERPA_ASR`；新增共享契约断言（Mock 与真实客户端同一套）、`npm run demo:asr` 与 E3 证据 EV-ASR-001。评审修正：socket 父目录强制 0700，`prime`/`release`/`reset` 在 V1 返回 `UNSUPPORTED`，`src/asr/index.ts` 提供 `registerAsrServiceProvider`。
- 首版文档包：需求、架构、接口、Schema、状态机、ADR 001–009、验收规范、P0–P13 生命周期、Prompt、Mock 示例与校验脚本。
- 无产品实现，无目标设备或真实 API 测试。
- 设计评审（grill-with-docs Round 1）：新增根目录 `GLOSSARY.md`、ADR-010（目标平台与本地优先）、ADR-011（C++20 audio-worker 与 Chotu 外部适配）、ADR-012（P4/P5 可并行的阶段门禁）；ADR-006/008/009 转 Accepted；更新 Open Questions 进展与交接说明。
- 文档工具链治理：`generate.py` 移入 `scripts/bootstrap/` 并加防误跑保护（其产物已导入于 `4b4d514`，重跑会覆盖全部初始状态）；`finalize.py` 收窄扫描范围；`validate.py` 豁免非文档包 Markdown；新增 `.venv`（jsonschema/referencing）使 `validate.py` 恢复可执行。
- 设计评审 Round 2/3：新增 ADR-013（回环 Web + CLI 非语音停止/审批入口，关闭 OQ-14）、ADR-014（默认 LLM 接本地 Magpie 网关，`location: "cloud"`，模型由用户手动指定、不预设默认值，弃用 Lemonade）、ADR-015（修订 `TEST-SEC-002` 为「默认无音频外发+白名单上游」与「离线 profile 公网连接=0」双判据，同步更新 `docs/11` 与 `tests/acceptance-test-matrix.md`）。`GLOSSARY.md` 补「非语音确认」术语。
- 设计评审 Round 4（收尾）：新增 ADR-016（通用 ACP v1 Adapter + 可移植 Agent Profile，关闭 OQ-09；启动路径用相对路径/`~` 变量/`search_path` 解析，不硬编码用户名；权限只回 `allow_once`/`reject_once`；`model` 无代码默认值），同步更新 `docs/08`、`docs/10` P11 WBS 与总览并行图、`lifecycle/P11/00`、`prompts/PHASE-11-AGENT-GATEWAY.md`。新增总体路线文档 `docs/16-DEVELOPMENT-ROADMAP-AND-ACTION-PLAN.md`（开发路线与行动纲要）并修正 ADR-010 旧 Lemonade/CLI 描述。
