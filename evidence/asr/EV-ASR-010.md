# EV-ASR-010 P4-V7 真引擎接入服务与 endpoint 双轨（目标机自测，E4）

> 文档版本 0.1.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境与依赖](#环境与依赖) · [构建与单一 ABI 核验](#构建与单一-abi-核验) · [验收标准对照](#验收标准对照) · [原始结果与内存](#原始结果与内存) · [诚实性与边界](#诚实性与边界) · [结论](#结论)

## 范围

P4-V7（[#48](https://github.com/Oshibuki/DIIS-audio-agent/issues/48)）目标机证据，等级 **E4**（本机即目标设备 Ryzen 7 7840HS，真实 sherpa-onnx 1.13.8 预编译库 + ORT 1.28.2 + 本地持久盘 `bilingual-zh-en-int8` 流式权重）。证明 `diis-asr-service` 在 `DIIS_BUILD_SHERPA_ASR=ON` 下以 `SherpaOnlineEngine` 真引擎运行，endpoint 规则正常产出 `final`、会话层 `finalize` 路径并存且竞争时恰一个 `final`，`IAsrEngine` 注入接缝可替换、客户端与 IPC 无需改动，线程数默认保守可配且进程内存入档。

本证据是 #48 的**行为自测与接线证明**，**不产出 CER**，也**不宣称 `TEST-ASR-001/002/003/004/009` 正式 PASS**（正式 E4 四子集实测属 V9 #51；`docs/11` 与 `lifecycle/P4/03-TEST-REPORT.md` 中这些 Test ID 继续保持 PLANNED / NOT RUN）。CI 的 `TEST-ASR-005/006/007/008` E3 PASS 状态保持不变。

## 环境与依赖

- 目标机：Deepin 25，x86_64，Ryzen 7 7840HS，GCC 12.3.0，CMake / Ninja；Node `v22.12.0`（仅用于 TS 客户端测试，服务本身为 C++ 二进制）；全程无 sudo、无下载、无模型落 `/tmp`。
- 依赖目录（持久盘）：`~/.pub-cache/hosted/pub.dev/sherpa_onnx_linux-1.13.8/linux/x64/`（仅链接，不重建；SHA-256 见 [EV-ASR-002](EV-ASR-002.md)）。
- 模型目录（持久盘，脚本内以 `${HOME}` 相对解析）：`~/WorkBuddy/spaces/2026_12_22_21-18-52/ltvox-personal-voice/tools/asr/models/bilingual-zh-en-int8/`（`encoder/joiner` int8 + `decoder` fp32 + `tokens.txt`）。
- 测试音频：模型包自带 `test_wavs/{1,2,3,46}.wav`（16 kHz 单声道 S16LE 短句）；不入 git、不计 CER。

## 构建与单一 ABI 核验

- 真引擎独立构建目录 `build/native-sherpa`（与 CI 用的 `build/native` 隔离）：`cmake -S native -B build/native-sherpa -G Ninja -DDIIS_BUILD_MODEL_SERVICES=ON -DDIIS_BUILD_SHERPA_ASR=ON`。
- 共享链接规则抽到 `native/services/asr/sherpa/SherpaOnnxPrebuilt.cmake`，V6 `selfcheck` 与 V7 `diis-asr-service`/`diis_asr_tests`/`diis-asr-demo` 共用同一模块；重构后 V6 `scripts/acceptance/sherpa-selfcheck.sh` 重跑仍 ALL CHECKS PASS（未改动 V6 原始证据文件）。
- `diis-asr-service` 带 `DT_RPATH`（`--disable-new-dtags`）指向 `DIIS_SHERPA_LIB_DIR`；`env -u LD_LIBRARY_PATH ldd` 只解析 1 个 `libsherpa-onnx-c-api.so` 和 1 个随附 `libonnxruntime.so`，系统 `libonnxruntime.so.*` 计数为 0。
- 抗混链加强验证：临时建立指向系统 ORT 1.21（`/usr/lib/x86_64-linux-gnu/libonnxruntime.so.1.21.0`）的 `libonnxruntime.so` 软链目录并作为 `LD_LIBRARY_PATH` 启动服务，实测推理后检查 `/proc/<pid>/maps`：进程内只映射 pub-cache 的 `libonnxruntime.so` 与 `libsherpa-onnx-c-api.so`，无第二个 ORT 进入进程。
- CI 默认口径 `DIIS_BUILD_SHERPA_ASR=OFF` 下 `build/native` 零 sherpa 链接依赖，CMake 直接不编译 `sherpa_engine.cpp`。

## 验收标准对照

| #48 验收标准 | 结果 | 实测依据 |
|---|---|---|
| 服务以真引擎运行，短句识别产出 partial 与 final | PASS | 默认 2 线程下 `1.wav` 产出 9 个 partial（`这是` → … → `这是第一种第二种叫呃与 ALWAYS什么`）与 1 个非空 `final`；`src/asr/` 未修改客户端同样取得 partial + final |
| endpoint 产出 final 与 finalize 兜底并存；竞争时 final 恰一个 | PASS | 纯 endpoint（不发 `finalize`）在约 5532 ms 自行产出 1 个 final；endpoint 先出后迟到 `finalize` 返回幂等 ack 且 `final=1`；`finalize` 先到时 `final=1`；规则阈值收紧后 4 轮近同时竞争每轮 `final=1, error=0`；native 单测覆盖同批 `[Endpoint, Final, Partial]`、重复 finalize 与多 segment 复位 |
| 首 partial 早于音频结束（设备侧自测，正式判定留 E4 切片） | PASS（自测） | 10 ms 实时喂入：`1.wav` 首 partial 在 1374 ms（音频结束 5095 ms，差 −3721 ms）、`2.wav` 在 415 ms（音频结束 4685 ms，差 −4270 ms）；`3.wav` 首 partial 在 1055 ms（见注 1） |
| 引擎可被注入接缝替换，客户端与 IPC 无需改动 | PASS | 同一 `src/asr/` `AsrServiceProvider`、同一 `schemas/` 与 `src/asr/spawn.ts` 未改一字，用 `args` 传入 `--engine sherpa --model-dir ...` 即可驱动真引擎；CI 切回 `FakeAsrEngine` 同一套契约断言全绿；native 测试自定义 `IAsrEngine` 子类直接注入 |
| 推理线程数默认保守且可配置，进程内存记录入证据 | PASS | `EngineConfig.num_threads` 默认 2（不传 flag 实测 stderr `ENGINE sherpa num_threads=2`）；`--num-threads 4` 实测 stderr `num_threads=4` 且识别正常；`/proc` RSS/PSS/HWM 采样见下表 |

注 1：`3.wav` 音频总长 8830 ms，内部停顿触发 endpoint，`audio_end_t_ms` 记为停止喂入时刻 6817 ms（首 partial 1055 ms 仍远早于音频自然结束）。离线加速喂入时 sherpa endpoint 按音频内静音样本时长触发（`v7-endpoint-late-fin` 在约 143 ms 喂入完成时刻前即产出 endpoint final）。

## 原始结果与内存

完整原始日志（含 `ctest`、`readelf`、`ldd`、逐事件、`MEM_SAMPLE`、`MAPPED_SO` 与 TS 测试 TAP）：[EV-ASR-010-selftest.stdout.txt](raw/EV-ASR-010-selftest.stdout.txt)；机器可读汇总：[EV-ASR-010-summary.json](raw/EV-ASR-010-summary.json)。复现命令：

```bash
DIIS_SHERPA_MODEL_DIR=<持久盘模型目录> scripts/acceptance/sherpa-service-check.sh
```

native `diis-asr-harness` 关键 `CLIP_JSON` 摘录：

| clip | 喂入模式 | partial 事件 | final 事件 | error 事件 | `service_final_count` | `finalize_timeout_count` | `first_partial_rel_ms` | 说明 |
|---|---|---|---|---|---|---|---|---|
| `v7-finalize-1` | 1.wav，realtime + finalize | 9 | 1 | 0 | 1 | 0 | −3721 | 默认 2 线程、默认 endpoint 阈值 |
| `v7-stream-2` | 2.wav，10 ms realtime + finalize | 12 | 1 | 0 | 1 | 0 | −4270 | 首 partial 早 4.27 s |
| `v7-stream-3` | 3.wav，10 ms realtime | 13 | 1 | 0 | 1 | 0 | −5762 | 喂至约 6815 ms 时内部停顿触发 endpoint（注 1） |
| `v7-endpoint-only` | 2.wav + 静音，realtime，不发 finalize | 12 | 1 | 0 | 1 | 0 | −5117 | 纯 endpoint 路径 |
| `v7-endpoint-late-fin` | 2.wav + 静音，offline，后补 finalize | 12 | 1 | 0 | 1 | 0 | −128 | endpoint 先出，迟到 finalize 无第二 final |
| `v7-threads-custom` | 46.wav，offline，`--num-threads 4` | 6 | 1 | 0 | 1 | 0 | −51 | 自定义 4 线程识别正常 |

进程内存（`/proc/<pid>/status` VmRSS、`/proc/<pid>/smaps_rollup` Pss、`VmHWM`，单位 KiB；仅 ASR 服务进程本身，不含客户端；下表为本文件最终代码重跑后的原始数值）：

| 采样点 | RSS (KiB) | PSS (KiB) | HWM 峰值 RSS (KiB) |
|---|---|---|---|
| 2 线程模型加载后 | 118552 | 114987 | 130740 |
| 2 线程多轮识别后（finalize / streaming / endpoint / late finalize） | 119764 | 116135 | 130740 |
| 4 线程模型加载后 / 识别后 | 119752 / 121044 | 116169 / 117397 | 131540 |
| 抗混链 hostile `LD_LIBRARY_PATH` 运行后 | 119948 | 116319 | 130732 |

换算：2 线程稳态 PSS ≈ 113.4 MiB（116135 KiB，约 118.9 MB），峰值 RSS HWM ≈ 127.7 MiB（130740 KiB），4 线程峰值 RSS HWM ≈ 128.5 MiB（131540 KiB）。代码评审后补充修复「endpoint Reset 后 `segment_final_emitted_` 未清零」并新增第 26 个 native 单测 `sherpa_engine_new_segment_after_endpoint_can_finalize`（`diis_asr_tests` 26/26 PASS），修复后完整 `sherpa-service-check.sh` 重跑全 PASS（上表即该次重跑数据）。按 docs/18 口径，ASR 服务 PSS 单独统计（不计入 ADR-006 350 MB 口径，留 P12 整机观察列出）；`ProviderCapabilities.expected_rss_mb` 仍保持 `null`（不虚报），PSS 实测值仅写入报告与证据。

TS 客户端未修改测试（`tests/contract/asr-sherpa-service.test.ts`）：3/3 PASS（短句 partial+final；endpoint 先至 + 迟到 finalize 与 finalize 先至；4 轮 endpoint/finalize 竞争窗口）。CI 默认 `DIIS_SHERPA_ASR_TEST` 未设时这 3 条 SKIP（不依赖 sherpa/模型）。

## 诚实性与边界

- 未产出 CER、未计算首字保留率 ≥95% 指标；正式 E4 指标与 `TEST-ASR-001/002/003/004/009` PASS 归 V9（#51）。
- 失败模式未绕过：模型路径在 `/tmp`、缺模型文件、线程数越界（<1 或 >64）、`DIIS_BUILD_SHERPA_ASR=OFF` 时请求 `--engine sherpa` 均在启动时以非零码拒绝；socket 父目录非 0700 仍拒绝启动。
- 修正了文档遗留的证据编号错位（记入 `DEC-P4-012`）：原 `docs/19` 把 `TEST-ASR-001..004` 指向已被 V1/V6 等占用的 `EV-ASR-001..004`，而 V4 手册原写四子集用 `EV-ASR-003..006` 又会撞上 `EV-ASR-005/006`。本切片证据取未占用的 `EV-ASR-010`；并同步 `docs/19`、`asr-device-acceptance.md` 与 `evidence/asr/README.md`，将 V9 正式 TEST 汇总证据改配 `EV-ASR-011..015`、四子集分次运行改配 `EV-ASR-016..019`，旧 `EV-ASR-003/004` 停用（对应 `.md` 尚未创建，不改动任何已有证据文件）。另 `scripts/acceptance/asr_e4_run.sh` 原实现未给服务传 `--engine sherpa`/`--model-dir` 且 CMakeCache 校验多了引号，本切片已修正并接入 `diis-asr-harness` 供 V9 直接使用。

## 结论

**PASS（E4，#48 切片验收自测）**：`diis-asr-service` 已接入真实 `SherpaOnlineEngine`（sherpa-onnx 1.13.8 + 随附 ORT 1.28.2，`DT_RPATH` 单组合），短句产出 partial 与 final，endpoint 与 `finalize` 双轨并存且竞争时恰一个 `final`，未修改的 `src/asr/` 客户端与 IPC 可直接驱动真引擎，线程默认 2 可配，RSS/PSS 已入档。#48 五条验收标准全部满足；正式四子集 E4 验收与 CER 仍待 V9（#51），P4 阶段门禁保持打开。
