# EV-ASR-001 P4-V1 最小端到端识别链路（FakeAsrEngine，E3）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [原始结果](#原始结果) · [结论](#结论)

## 范围

P4-V1（#45）的沙箱证据，等级 **E3**：真实 `diis-asr-service` 进程 + `FakeAsrEngine`，经 UDS 长度前缀 JSON 控制面与 memfd `FrameRing` 数据面驱动；服务入口把 48 kHz/2ch S16LE 10 ms 帧下混并重采样为 16 kHz 单声道，事件 `SampleRange` 以 16 kHz 采样数表达；`src/asr/` 的 `AsrServiceProvider` 通过 `/proc/<pid>/fd` 附着服务自有 memfd，并与 P2 Mock 共用 TEST-CON-001/004/007 断言。包括握手/能力/Registry、partial→final、generation 隔离、cancel 幂等、控制面 JSON 不含 PCM、socket 父目录 0700 强制，以及 V1 范围外的 `prime`/`release`/`reset` 返回 `UNSUPPORTED`。

不包含：真实 sherpa 引擎、模型权重、CER/准确率、目标机音频设备、E4 任何结论；`prime` 预滚、finalize 超时兜底与引擎崩溃恢复属于 P4-V2/V3，本切片对 `prime`/`release`/`reset` 明确返回 `UNSUPPORTED`，不保留空实现。P4-V2（#46）起这三个端点已实现，本文的 `UNSUPPORTED` 断言仅记录 V1 状态，现由 [EV-ASR-005](EV-ASR-005.md)、[EV-ASR-007](EV-ASR-007.md)、[EV-ASR-008](EV-ASR-008.md) 取代。

## 环境

沙箱 Linux（见 [EV-ENV-001](../environment/EV-ENV-001.md)）：C++20 / CMake / Ninja / g++，Node 24，无 sherpa、无模型、无声卡。构建开关 `DIIS_BUILD_MODEL_SERVICES=ON`；`DIIS_BUILD_SHERPA_ASR` 固定 OFF。

## 原始结果

复现命令：

```bash
npm run test:native:model-services
npm run test:contract
npm run demo:asr
```

`npm run demo:asr`（完整原始输出：[EV-ASR-001-demo.stdout.txt](raw/EV-ASR-001-demo.stdout.txt)）：

```text
PARTIAL 部分结果 1600
PARTIAL 部分结果 3200
PARTIAL 部分结果 4800
PARTIAL 部分结果 6400
PARTIAL 部分结果 8000
FINAL   你好，DIIS。
STATS   partial=5 final=1
```

`diis_asr_tests`：

```text
PASS resampler_preserves_tone_amplitude_and_frequency
PASS resampler_rejects_alias_band
PASS resampler_passthrough_at_16k_mono
PASS ring_layout_matches_frame_ring_geometry
PASS session_partial_final_and_range
PASS session_rejects_stale_generation_frames
PASS session_pins_wildcard_generation_on_first_frame
7 cases, 0 failed
```

契约套件（Mock 与真实客户端）：

```text
✔ TEST-CON-001 真实服务：握手、能力声明与 Registry 注册
✔ TEST-CON-001 真实服务：claim/push/finalize 产出 partial 与唯一 final
✔ TEST-CON-004 真实服务：事件 sample range 使用 16 kHz 采样数并保留 generation
✔ TEST-CON-007 真实服务：cancel 幂等且零后续事件
✔ P4-V1 范围：prime/release/reset 返回 UNSUPPORTED
✔ P4-V1 安全边界：拒绝非 0700 socket 父目录
✔ 核心不变量 1：真实链路控制面 JSON 不含 PCM
...（Mock/路径/IPC 用例省略，见 tests/contract/）
ℹ tests 32
ℹ pass 32
ℹ fail 0
```

## 结论

P4-V1 的进程边界、重采样、partial→final、generation 范围、cancellation、socket 父目录 0700 与 V1 范围外端点拒绝 **PASS（E3）**；控制面 JSON 经 trace 断言不含 PCM 字节。目标机真实引擎与识别质量仍属 E4，未在本证据中声明。
