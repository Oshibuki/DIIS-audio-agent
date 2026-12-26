# EV-TTS-001 P5-V5 LtVox 上游桥接真引擎三声线合成与拒启校验（E4，目标机）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [操作步骤](#操作步骤) · [原始结果](#原始结果) · [结论](#结论)

## 范围

工单 #60（P5-V5）的目标机 E4 手动验证记录：DIIS 自写 CMake 只读引用 pin `811d669b07eebcf96c9ad2b72fa022823eeef1c5` 的 LtVox 上游（Apache-2.0），桥接 TU（`esp_timer.h` shim、`ch8_speaker01..03` 数组加载与 magic 校验、blob 加载校验、`ch8_voice_bytes()` 工作区）之上实现 `LtVoxEngine : ITtsEngine`，经真实 `diis-tts-ltvox-service --engine ltvox` 子进程 + `src/tts/` 真实客户端完成三声线各一段中文的流式合成：非零 16 kHz mono s16le PCM、每段恰好一次 `segment_done`、零 `error` 事件；以及模型缺失/坏 magic/`/tmp` 路径的启动拒绝。

不包含：`TEST-TTS-001..007` 任何正式 PASS（正式判据属 #63/#64/#65 E4 切片）；PipeWire 播放；24k/48k 重采样（#58）；首包延迟统计口径（本记录只留单次观测值）。本记录为「真引擎可用性 + 拒启纪律」的 E4 实测证据。

注：service 级运行需要 `service.cpp::make_engine` 的 `#ifdef DIIS_TTS_HAS_LTVOX` 接缝（与 #57 负责人核对由其 V2 提交落地的最小 diff）；本记录运行时该接缝在 p5/v5 工作树临时应用、验证后还原，`p5/v5` 分支本身不触碰 `service.cpp`。`selfcheck` 与 ctest 拒配测试不受该接缝影响，可在本分支直接复现。

## 环境

目标机（本机，见 [EV-ENV-001](../environment/EV-ENV-001.md) 口径）：Deepin 25 / 内核 6.18.63，node 22.12+，CMake/Ninja/g++ C++20。上游 checkout 经 `LTVOX_UPSTREAM_DIR` 指定（含 `.git`、pin HEAD、`main/engine/` clean），模型 blob 位于上游 `models/`（仓库外持久盘，未入 git）。构建目录 `build/native-ltvox`（`-DDIIS_BUILD_MODEL_SERVICES=ON -DDIIS_BUILD_LTVOX_TTS=ON -DDIIS_BUILD_LTVOX_SELFCHECK=ON`）。

## 操作步骤

复现命令（在仓库根）：

```bash
# 上游强校验拒配测试（默认 OFF 构建即可跑，CI 亦跑）
npm run test:native:model-services   # ctest 含 diis_tts_ltvox_reject_tests

# ON 构建 + 目标机自检（三声线直连引擎）
LTVOX_UPSTREAM_DIR=<pinned checkout> npm run test:ltvox:target
build/native-ltvox/services/tts-ltvox/selfcheck/diis-ltvox-selfcheck \
  --model-dir <pinned checkout>/models --out-prefix build/evidence-ltvox/selfcheck

# 真引擎三声线 E4（service + TS 客户端；需 #57 接缝在树）
DIIS_LTVOX_TTS_TEST=1 DIIS_LTVOX_MODEL_DIR=<checkout>/models \
DIIS_LTVOX_TTS_SERVICE_BIN=build/native-ltvox/services/tts-ltvox/diis-tts-ltvox-service \
DIIS_LTVOX_EVIDENCE_DIR=evidence/tts/raw \
node --test --experimental-strip-types tests/contract/tts-ltvox-service.test.ts
```

## 原始结果

`diis-ltvox-selfcheck`（完整原始输出：[EV-TTS-001-selfcheck.stdout.txt](raw/EV-TTS-001-selfcheck.stdout.txt)）：

```text
ltvox: upstream LtVox ESP32-C3 engine Apache-2.0 (lotsbiss and contributors), pinned commit 811d669b07eebcf96c9ad2b72fa022823eeef1c5
ltvox: workspace 94624 bytes from ch8_voice_bytes() (16-byte aligned, single synthesis worker); resident model blobs 867820 + 135792 + 1278993 bytes
ch8_voice_bytes=94624 ch8_sample_rate=16000
voice=1 style=1 rc=0 sink_calls=411 samples=82200 bytes=82200 samples_eq=1
voice=2 style=1 rc=0 sink_calls=414 samples=82800 bytes=82800 samples_eq=1
voice=3 style=1 rc=0 sink_calls=464 samples=92800 bytes=92800 samples_eq=1
SELF_CHECK=OK voices=3 format=16000/mono/s16le
```

service + 真实客户端三声线（JSON 度量：[ltvox-three-voices.json](raw/ltvox-three-voices.json)；runner 输出：[EV-TTS-001-service-run.stdout.txt](raw/EV-TTS-001-service-run.stdout.txt)）：

| voice_id | audio_chunks | pcm_bytes | first_audio_ms | segment_done | error_events | PCM 样本峰值 |
|---|---|---|---|---|---|---|
| ltvox-01（男） | 66 | 126,000 | 5 | 1 | 0 | 15,909 |
| ltvox-02（女） | 63 | 119,200 | 4 | 1 | 0 | 20,813 |
| ltvox-03（女） | 77 | 146,400 | 4 | 1 | 0 | 19,291 |

PCM 转储 `raw/ltvox-0X-zh.pcm` 为 16 kHz mono s16le 非零长度（sha256 见 JSON；二进制不入库，`.gitignore` 已覆盖 `*.pcm`）。`first_audio_ms` 为单次观测（本机宿主速度，非 TEST-TTS-001 的 p50/p95 口径）。服务 banner 实测含 `ENGINE ltvox voice=ltvox-02 style=1` 与上述 Apache-2.0/pin/workspace 行。

拒启（同 runner 内断言）：模型目录不存在 → `init failed ... cannot resolve path`；acoustic 头 8 字节篡改 → `init failed ... magic mismatch ... expected LV16U002`；合法 blob 但放 `/tmp` 下 → `init failed ... must not be under /tmp or /var/tmp`——服务均以退出码 2 拒启，无降级。`SELF_CHECK=REJECT_INIT` 同路径另有 selfcheck 层复测（含 spk magic 篡改、vocoder 截断两例）。

上游只读性（[EV-TTS-001-upstream-zero-write.txt](raw/EV-TTS-001-upstream-zero-write.txt)）：ON 构建与全部 E4 运行前后 `git status --porcelain` 与 `git rev-parse HEAD` 快照逐字节一致（porcelain 为空、HEAD=pin）；对象文件仅落 `build/native-ltvox/`；git 调用带 `GIT_OPTIONAL_LOCKS=0` 且清空 `GIT_*` 防污染。

## 结论

- `DIIS_BUILD_LTVOX_TTS=ON` + 合法 `LTVOX_UPSTREAM_DIR`：目标机构建成功，上游零写入（✓ Acceptance 1）。
- 三项强校验各有一例拒配 + 阳性对照（ctest `diis_tts_ltvox_reject_tests`，100% passed）（✓ Acceptance 2）。
- 真引擎三声线各一段中文：非零 16 kHz mono s16le PCM、`segment_done` 恰一次、零 error 事件（✓ Acceptance 3；正式 E4 首包/播放判据仍归 #63-#65）。
- capabilities 深比对：无克隆/微调/语速字段，`style` 0–3 为 Provider 配置项（✓ Acceptance 4）。
- 模型缺失/坏 magic/`/tmp` 路径 → 启动即拒、退出码 2、错误可诊断（✓ Acceptance 5）。
- 许可证：上游源码未 vendor；构建配置 banner、引擎 init banner、selfcheck 输出与文档均注明 Apache-2.0 与 pin（✓ Acceptance 6）。

可信度：本机真实执行、原始输出落盘；E4 等级限于「本机即目标机」的事实与未挂任何 TEST-TTS 正式判据。
