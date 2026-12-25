# EV-ASR-002 P4-V6 目标机 sherpa 构建与独立推理自检（E4）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [环境](#环境) · [头文件来源与校验和](#头文件来源与校验和) · [链接与 ABI 核验](#链接与-abi-核验) · [原始结果](#原始结果) · [失败模式与诚实性](#失败模式与诚实性) · [结论](#结论)

## 范围

P4-V6（[#44](https://github.com/Oshibuki/DIIS-audio-agent/issues/44)）的目标机证据，等级 **E4**（本机即目标设备，真实预编译库与真实权重）。目的：前置证伪 RK-14（头文件版本不匹配 / ORT 混链），**不接入 `diis-asr-service`**（真引擎接入属 V7 #48），不产出 CER/准确率（属 V9 #51）。覆盖验收标准六项：仅补官方头文件、单一 sherpa+ORT 固定目录解析（不依赖 `LD_LIBRARY_PATH`）、独立自检二进制对短音频输出非空文本、头文件来源/版本/校验和入档、模型与依赖均在持久盘（禁 `/tmp`）、失败模式如实记录。

## 环境

- 目标机：Deepin 25，x86_64，GCC 12.3.0，CMake / Ninja；全程无 sudo、无下载、无 `/tmp` 落盘。
- 依赖目录（持久盘，固定）：`~/.pub-cache/hosted/pub.dev/sherpa_onnx_linux-1.13.8/linux/x64/`（仅链接，不重建）。
- 模型目录（持久盘）：本机 `ltvox-personal-voice/tools/asr/models/bilingual-zh-en-int8/`（流式双语 Zipformer int8 三件套 + `tokens.txt`）。
- 构建开关：`DIIS_BUILD_SHERPA_SELFCHECK=ON`、`DIIS_BUILD_AUDIO_WORKER=OFF`；`DIIS_BUILD_SHERPA_ASR` 仍 OFF（本切片不接入服务）。

## 头文件来源与校验和

P0 盘点时本机 Linux pub-cache 包内无头文件；本次核实本机**已存有同版本 v1.13.8 官方 C/C++ 头文件**（Flutter pub-cache 内 macOS/iOS framework 的 `Headers/sherpa-onnx/c-api/`，与 Linux 预编译库同属 sherpa-onnx 1.13.8 官方发布，Apache-2.0），无需下载。仅取头文件与许可证，放入 `native/services/asr/sherpa/include/sherpa-onnx/c-api/`（持久盘、入 git）：

| 文件 | 来源 | SHA-256 |
|---|---|---|
| `c-api.h` | 本机 pub-cache `sherpa_onnx_macos-1.13.8` macOS framework Headers（与 `pub.flutter-io.cn` macOS 及 `pub.dev` iOS 同版本副本逐字节一致） | `2a1b95084be8fd1deb3228fcad2fd3f7f0258b64582f7402281ec174c7b7f4ce` |
| `cxx-api.h` | 同上 | `5b02af132b382a82addfa47f927d9cb41bb71d8598d78253ded41410fb12dbda` |
| `LICENSE` | 同上，Apache-2.0 | `cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30` |

ABI 交叉核验：`c-api.h` 声明的 167 个非 OHOS 函数与 `libsherpa-onnx-c-api.so` 导出符号逐一匹配（12 个 `*OHOS` 构造器为 HarmonyOS 专用，Linux 不导出，符合预期）；库自身 `SherpaOnnxGetVersionStr()` 返回 `1.13.8`、`SherpaOnnxGetGitSha1()` 返回 `8b5a9990`，确认头文件与库版本一致。

预编译库（`DIIS_SHERPA_LIB_DIR` 固定目录，未重建）：

| 文件 | SHA-256 |
|---|---|
| `libsherpa-onnx-c-api.so` | `892443aed68181c59fc2b21c8ece04da7406bb9960f4fb65ed046baf21ae3755` |
| `libonnxruntime.so`（随附，ORT `1.28.2`） | `4b3607aebd1784b26b6f9b20e4bd974c7ab8287043e4d095cb7d2cb40b5e566e` |

## 链接与 ABI 核验

`diis-sherpa-selfcheck` 仅链接 `libsherpa-onnx-c-api.so`，以 `-Wl,--disable-new-dtags` 写入 `DT_RPATH` 指向固定目录（优先级高于 `LD_LIBRARY_PATH`），库自带的 `RPATH=$ORIGIN` 解析同目录随附 ORT。`env -u LD_LIBRARY_PATH ldd` 结果：`sherpa_c_api_count=1`、`bundled_ort_count=1`、`system_ort_soname_count=0`；两者均解析自 `DIIS_SHERPA_LIB_DIR`，无系统 ORT 1.21/1.32 混链。CMake 在 `DIIS_SHERPA_LIB_DIR` 位于 `/tmp` 或缺少任一 `.so` 时直接 `FATAL_ERROR`，不绕过。

## 原始结果

完整原始输出（含时间戳、全部 SHA-256、`readelf -d`、`ldd`、逐条 partial/final）：[EV-ASR-002-selfcheck.stdout.txt](raw/EV-ASR-002-selfcheck.stdout.txt)。复现命令：`scripts/acceptance/sherpa-selfcheck.sh`。

关键输出：

```text
SHERPA_VERSION 1.13.8
SHERPA_GIT_SHA1 8b5a9990
ORT_VERSION 1.28.2
WAV .../bilingual-zh-en-int8/test_wavs/1.wav samples=81600 duration_s=5.1
PARTIAL 这是第一种第二种叫呃与 ALWAYS
FINAL 这是第一种第二种叫呃与 ALWAYS什么
STATS partials=9 endpoints=0 nonempty=1
PASS sherpa self-check: single coherent sherpa+ORT ABI and non-empty streaming transcription
```

权重 SHA-256（持久盘）：encoder `db6f5155…e9ad23f06478ec3794fbb`、decoder `89be509a…8e7ba9f8507b21e0906`、joiner `bdda356d…d06520be408d287073667b9`、tokens `a8e0e4ec…4a5c0134a7eaa2ffca595a6334d54c00da858841d3`（完整值见 raw 输出）。

## 失败模式与诚实性

自检脚本与二进制按失败模式返回不同错误码，**不绕过、不用 Mock 或 Python 绑定替代**：头文件/库版本不匹配 → 退出码 2（`version mismatch`）；符号冲突或模型加载失败 → 5（`CreateOnlineRecognizer returned null`）；混链或缺失 ORT → 脚本 `ldd` 断言失败；模型缺文件 → 4；短音频识别为空 → 6。本次全部未触发。

本证据只证明依赖链与独立推理可用；**不是 CER/准确率证据**，也不代表 `diis-asr-service` 已接入 sherpa（V7 另验），亦不将 E3 冒充 E4。

## 结论

**PASS（E4）**：仅补官方 v1.13.8 头文件即完成构建，进程内只有一套自洽的 sherpa 1.13.8 + ORT 1.28.2（固定目录 `DT_RPATH`，不依赖 `LD_LIBRARY_PATH`），本地流式双语 Zipformer int8 权重对 5.1 s 短音频输出非空文本；头文件、库、权重均在持久盘且校验和入档。**RK-14 的技术前置已证伪**（RK-14 状态与残余披露已由 P4-V11 #53 更新，仍保持 Open 并写明换机重建约束）。
