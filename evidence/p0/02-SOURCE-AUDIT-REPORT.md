# P0 源码调查报告

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-25 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[审计对象与 Git 基线](#审计对象与-git-基线) · [目录布局与构建系统审计](#目录布局与构建系统审计) · [核心抽象接口（`runtime/turn/ports.hpp`）](#核心抽象接口runtimeturnportshpp) · [LtVox TTS 接口、流式、取消与重入性审计（OQ-02 核心）](#ltvox-tts-接口流式取消与重入性审计oq-02-核心) · [sherpa-onnx 与 ORT 库存及 ABI 边界](#sherpa-onnx-与-ort-库存及-abi-边界) · [ASR / KWS / VAD 模型权重本机盘点](#asr--kws--vad-模型权重本机盘点) · [其他运行时源码观察](#其他运行时源码观察) · [OQ-02 正式回答摘要](#oq-02-正式回答摘要)


本报告给出对 Chotu kit 仓库、LtVox 上游引擎源码与 sherpa-onnx/ORT 相关代码接口的只读静态审计结论，正式回答 OQ-02。审计全程未修改任何外部仓库文件、未执行其构建脚本、未启动其推理二进制。证据等级以 E2（源码静态阅读）为主，配合 E4（git 状态、文件系统与已安装库快照）。

## 审计对象与 Git 基线


| 对象 | 路径 | 版本 / 分支 | 状态证据 |
|---|---|---|---|
| Chotu kit 仓库 | `/home/chjlxxc/CodeBuddy/chotu-cn-coding-agent-kit` | HEAD `2d7fea6f17cea0f7115cec0714791ccdc40b7313`，分支 `feature/g7-g8-g9`（与 `origin/feature/g7-g8-g9` 一致），远端 `https://github.com/Oshibuki/chotu-tts-audio-agent.git` | E4：[raw/chotu-git-head.txt](raw/chotu-git-head.txt)、[raw/chotu-git-remotes.txt](raw/chotu-git-remotes.txt)、[raw/chotu-git-before.txt](raw/chotu-git-before.txt) |
| Chotu 工作区预存改动 | 同上 | 调查开始前即存在 5 个未暂存修改（`runtime/cloud/state_machine.cpp`、`runtime/turn/live_source.hpp`、`runtime/turn/wav_source.cpp`、`runtime/turn/wav_source.hpp`、`tools/turn/resident_loop.cpp`）与未跟踪目录 `tools/soak/`；这些文件 mtime 均在 2026-12-24，早于本次 P0 | E4：[raw/chotu-git-porcelain-before.txt](raw/chotu-git-porcelain-before.txt)、[raw/chotu-git-porcelain-after.txt](raw/chotu-git-porcelain-after.txt)。调查前后 `git status --porcelain=v1` 逐字节一致（一致=true），事后复核使用 `GIT_OPTIONAL_LOCKS=0` 避免 git 写索引锁 |
| LtVox 固件上游源码 | `/home/chjlxxc/WorkBuddy/spaces/2026_12_22_21-18-52/ltvox-personal-voice/source/ltvox-esp32c3` | 独立 git 仓库，HEAD `811d669b07eebcf96c9ad2b72fa022823eeef1c5`（与 kit `PROJECT_STATUS.md` 记录的 `lotsbiss/ltvox-esp32c3` `811d669` 一致）；外层 `ltvox-personal-voice` 目录本身不是 git 仓库 | E4：[raw/ltvox-upstream-check.txt](raw/ltvox-upstream-check.txt)、[raw/model-and-audio-extra-checks.json](raw/model-and-audio-extra-checks.json) |

**关键边界结论（支持 ADR-011 与 ADR-016）**：Chotu kit 当前工作区是他人正在推进 G8/G9 的在途工作树，且自带未提交改动。DIIS **绝不能**在该目录执行 checkout/reset/clean/apply-patch/构建写入，也不能把该目录当作可直接重编译的静态依赖源树原地改动。按 ADR-011，Chotu 对 DIIS 仅作「外部适配/接口参考」，DIIS 自己的代码放在本仓库 `native/` 与 `src/` 下，需要链接的开源引擎源码（Apache-2.0 的 LtVox 上游）从干净的 LtVox 上游目录以**只读源码引用编译**到 DIIS 自己的独立构建目录（`build/` 或显式可配置构建目录，禁止用 `/tmp`）。

## 目录布局与构建系统审计


### 纠正文档假设：kit 无 CMake，采用 shell 脚本直接调 g++


- 全仓查找 `CMakeLists.txt` 结果为 0（E4：[raw/kit-cmake-files.txt](raw/kit-cmake-files.txt)、[raw/chotu-cmake-grep-all.txt](raw/chotu-cmake-grep-all.txt)）。早期脚本因只 grep `src/`、`include/` 且假定 CMake 目标导致符号搜索结果为空（[raw/kit-symbols-grep.txt](raw/kit-symbols-grep.txt) 为 0 字节），改为检查真实源码目录 `runtime/` 后确认实现均在 `runtime/<module>/` 下（E2：[raw/kit-runtime-tree.txt](raw/kit-runtime-tree.txt)、[raw/kit-symbols-runtime.txt](raw/kit-symbols-runtime.txt)）。
- 构建入口是 `tools/**/*.sh`（E2：[raw/kit-build-system.txt](raw/kit-build-system.txt)）：
  - `tools/audio/build_audio_loopback.sh`：直接 `g++ -std=c++17 -O2 -Wall -Wextra -Werror` 编译 `runtime/audio/{resample,pipewire_backend,pulse_backend,alsa_backend,select,ports_adapter}.cpp`，依赖 `pkg-config` 的 `libpipewire-0.3 libpulse-simple alsa`。本机这三个 pkg-config 均可用（1.6.4 / 17.0 / 1.2.15.3），故音频采集播放层代码**可在本机独立编译**（P3 可借鉴其 PipeWire/ALSA 后端设计，但 DIIS 自身代码基线按 ADR-011 用 C++20）。
  - `tools/turn/build_resident_loop.sh` 与 `tools/turn/build_file_turn.sh`：硬编码 `SHERPA_BUILD="/tmp/g2/sherpa-onnx/build"`、`SHERPA_SRC="/tmp/g2/sherpa-onnx"`、`ORT_RPATH="/tmp/g2/ortpy/onnxruntime/capi"`，默认 `OUT="/tmp/g6"`（E2：[raw/kit-build-and-model-details.txt](raw/kit-build-and-model-details.txt)）。
  - 实测本机 **`/tmp/g2` 与 `/tmp/g6` 均不存在**（`/tmp` 为 tmpfs，重启即清空），kit 仓库内也没有预编译好的 `resident_loop` 或 `libsherpa-onnx-cxx-api`（仓库内除 `scripts/check.sh` 外无预编译可执行文件或 `.so`，E4：[raw/kit-build-and-model-details.txt](raw/kit-build-and-model-details.txt)）。

结论：Chotu 仓库的端到端 `resident_loop` **当前既不能直接运行（无二进制与 `/tmp/g6` 模型缓存），也不能原样用其 shell 脚本重编译（缺 `/tmp/g2` 下的 sherpa-onnx 源码构建与 Python ORT 目录）**。DIIS 不应试图修复或改写 Chotu 的构建脚本，而应在自有 `native/audio-worker` 中建立自己的 CMake 构建（CMake 3.31.4 已装），按需编译 LtVox 上游引擎源文件与自有适配层，并显式链接 sherpa-onnx 与 ORT 共享库。

## 核心抽象接口（`runtime/turn/ports.hpp`）


证据：E2，`/home/chjlxxc/CodeBuddy/chotu-cn-coding-agent-kit/runtime/turn/ports.hpp`（只读审阅）。

| 接口 | 签名要点 | 能力判定 |
|---|---|---|
| `PcmClip` | `std::vector<std::int16_t> samples; int rate = 16000;` | 单块单声道 PCM16 容器，非零拷贝环形缓冲抽象 |
| `AudioIn` | `virtual bool read(PcmClip* clip) = 0` | 按窗口读取一段音频；不携带 DIIS 要求的硬件时间戳/序列号字段（DIIS 音频帧时间基准须由 P3 自有层实现，见 ADR-003） |
| `AudioOut` | `virtual int write(const std::int16_t* pcm, std::size_t n) = 0` | 阻塞写 PCM16，返回非零表示中止；没有内置播放位置回报（P7 HEARD 账本须用 PipeWire 时钟/回调自测，RK-07 保持 Open） |
| `KwsPort` | `virtual bool wake_hit(const PcmClip& clip) = 0` | 窗口级关键词命中布尔值 |
| `VadPort` | `virtual bool segment(const PcmClip& clip, size_t* begin, size_t* end) = 0` | 段级语音边界检测，非连续逐帧 VAD 概率流接口 |
| `AsrPort` | `virtual bool transcribe(const PcmClip& clip, std::string* text) = 0` | **整段转写接口**（`sherpa_asr.hpp` 注释虽写 streaming Zipformer 与 200ms 分块解码，但对外的 `AsrPort` 是一次 `transcribe` 返回完整 `text`，**不向调用方暴露 partial hypothesis 流**） |
| `TtsPort` | `using Sink = int(*)(void* user, const int16_t* pcm, int n, int rate); virtual int speak(const std::string& text, uint64_t request_id, Sink sink, void* user) = 0` | **同步流式回调合成**：合成过程中通过 `Sink` 增量吐出 PCM；`Sink` 返回非零即中止当前合成 |

对 DIIS 架构的直接影响：

1. **不能直接复用 kit 的 `AsrPort` 充当 DIIS 流式 ASR Provider**（DIIS 需要流式 partial/final 事件与 request 级取消）。P4 应直接在 DIIS 自有 ASR 服务进程中调用 sherpa-onnx 的 OnlineRecognizer 流式 API（详见下文权重与库存量）。
2. **kit 的 `AudioIn`/`AudioOut` 不暴露采样级时钟与丢帧统计**，P3/P7 按 ADR-003（音频时间基准）与 ADR-005（播放账本）在 DIIS 自有 `audio-worker` 内实现。

## LtVox TTS 接口、流式、取消与重入性审计（OQ-02 核心）


### 类封装层：`runtime/tts/ltvox_tts.hpp` 与 `.cpp`


证据：E2，`kit/runtime/tts/ltvox_tts.hpp`（[raw/kit-ltvox-tts-hpp.txt](raw/kit-ltvox-tts-hpp.txt)）与 `kit/runtime/tts/ltvox_tts.cpp`（[raw/kit-ltvox-tts-cpp.txt](raw/kit-ltvox-tts-cpp.txt)）。

- 类名 `chotu::turn::LtvoxTts`，`Config` 含三个模型文件路径 `lexicon`、`acoustic`、`vocoder`，以及说话风格 `style = 3`。
- 构造时一次性把三个文件读入内存（`std::vector<uint8_t>`），调用 `ch8_sample_rate()` 得到采样率（上游 `stream8.cpp` 返回常量 **16000** Hz，单声道 PCM16；上游 `flow_app.inc` 每次 utterance 回调粒度对应 12.5 ms / 200 样本块，与 `live8.h`「增量回调」契约一致——OQ-02 预审中 16 kHz、12.5 ms 粒度属实）。
- `speak()` 调用固件级函数 `ch8_say_utf8(&voice, text, size, style, arena, arena_bytes, &ch8_sink, &thunk, &stat)`，同步阻塞至合成结束或中止，PCM 经 `Sink` 回调增量输出。
- 返回码契约（上游 `main/engine/live8.h` 明确注释，E2，[raw/ltvox-ch8-api-grep.txt](raw/ltvox-ch8-api-grep.txt)）：
  - `0`：成功（但若在后期子句出错/中止前已回调部分音频，`live8.h` 明确说明「Earlier audio may have been emitted when a later clause fails」，故 `0` 之前的非零返回仍可能已吐出部分音频——Playback 账本不能假设失败返回 = 0 播放）。
  - `-1`：参数非法（如 `style` 不在 0..3、`bytes < ch8_voice_bytes()`）；`-2` 等 `-1..-6`：文本/UTF-8 解析错误（`live8.cpp` 中非法 UTF-8 返回 `-2`）；`-8`：无效音色标签（如非 `[01]`/`[02]`/`[03]`）；`-14`：无效模型/模型未加载（`LtvoxTts` 未加载成功时也返回 `-14`）；**`-15`：取消（callback 返回非零中止）或 sink 写入失败**。
  - 取消机制：**没有独立 `cancel()` 方法或线程安全句柄取消函数**，唯一同步中止手段是 **`Sink` 回调返回非零**，引擎在下一个输出块边界停止并返回 `-15`。若外部在另一线程直接杀死线程而不让回调返回非零，会破坏 arena 状态。DIIS 适配器应通过原子布尔标志让 `Sink` 回调立即返回非零来实现协作式取消，超时未返回 `-15` 再按进程级隔离策略终止整个独立 TTS 子进程。

### 四个必须记录的封装层陷阱（OQ-02 正式结论的关键修正）


1. **`request_id` 被完全忽略**：`ltvox_tts.cpp` 第 85 行明确写 `(void)request_id;`，直接把 `ch8_say_utf8` 跑到底（除非 sink 主动中止）。因此 kit 注释中 `turn_engine.hpp` 的「话语级 request_id 取消」是在**外层状态机/播放守卫层**通过丢弃或中止实现的，而不是 LtVox 引擎识别 request_id。DIIS 的 `TtsProvider` 适配层必须自己在 `Sink` 闭包中核对当前活跃 `request_id` 与取消纪元（`epoch`），一旦失配或收到取消即返回非零，绝不能依赖 `request_id` 参数传入引擎。
2. **同进程多实例互相覆盖全局指针（不可重入）**：`ltvox_tts.cpp` 构造函数把 `extern "C"` 全局变量 `acoustic`、`vocoder` 直接赋值为**本实例** `impl_->acoustic_blob.data()` / `vocoder_blob.data()`（依赖 `tests/tts/g6_bridge.cpp` 提供的同名全局指针）。两个 `LtvoxTts` 实例即使路径相同，后构造者也会覆盖全局指针；若加载不同模型文件则前一个实例的合成可能读到错误基址。
3. **工作 arena 是进程全局单例**：`tests/tts/g6_bridge.cpp` 中 `g6_work_arena()` 固定返回静态全局数组 `ch8_voc_buf + C3_WORK_OFFSET`（`uint8_t ch8_voc_buf[C3_WORK_OFFSET + C3_WORK_BYTES]`）。`live8.h` 注明 scratch 在单次 `ch8_say_utf8` 内原地复用且不能与只读数据重叠——**两个线程在同一进程同时调用 `speak()` 会并发读写同一块全局 arena，导致语音数据错乱甚至内存破坏**。`LtvoxTts` 类内部没有任何互斥锁保护 arena。
4. **kit 自带桥接文件含硬编码用户绝对路径**：`tests/tts/g6_bridge.cpp` 的 `AssetFiller` 构造函数把全局说话人数组 `ch8_speaker01/02/03`（各 12784 字节）写死从 `/persistent/home/chjlxxc/WorkBuddy/spaces/.../models/u16/{01,02,03}.spk` 读取；若文件缺失只向 stderr 打印一行 `g6_bridge: cannot load ...`，**仍继续构造**，后续合成音色可能异常。这违反 Q20「跨用户名可移植路径」要求。

**工程裁决（P5 与 Q18 的直接输入）**：

- **双 TTS 实例隔离（`TEST-TTS-007`）必须用两个独立 OS 进程**（例如 DIIS `tts-worker` 主实例 + 第二独立 `tts-worker` 进程或 Mock 进程），**严禁在同一进程内 `new` 两个 `LtvoxTts`**。这与 ADR-011 独立模型服务进程及用户 Q18 选择完全一致。
- DIIS 在自有 `native/` 代码中编写**自己的精简桥接 TU**（参照 `g6_bridge.cpp` 的符号契约：提供 `ch8_speaker01..03` 存储与设置函数、`ch8_wide_buf`、`ch8_voc_buf` 所属 arena、`acoustic`/`vocoder` 指针绑定、`ch8_preload`/`ch8_service` 空实现、`ch8_overflow`/`ch8_acoustic_us` 等），**只编译干净的 LtVox 上游 `main/engine/` 源码**（Apache-2.0），不链接 kit 的 `tests/` 文件，从而：①去除 `/persistent/home/...` 硬编码，说话人 `.spk` 路径由 DIIS 配置经 `realpath` 解析后显式加载并校验大小（12784 字节）；②每个独立 TTS 进程启动时确定唯一模型配置，避免运行期换模型指针竞争。
- kit 源码中的固件桥接注释说明 x86 移植在数值一致性上已通过 kit 自测 G6（`PROJECT_STATUS.md` 声称与 `qemu-riscv32` + `mac32.S` 70000/70000 样本一致、RTF 0.020–0.021、VmHWM 约 6.4MB）。注意：**这些是 kit 仓库自报的历史测试证据（E1/外部仓库报告，非 DIIS 本次实测，E3/E4 须待 P5 在 DIIS 自身验收矩阵中复测）**，P0 未运行其测试，不将其标为 DIIS 测试 PASS。

## sherpa-onnx 与 ORT 库存及 ABI 边界


| 资产 | 本机位置 | 现状（E4） | 对 DIIS 的影响 |
|---|---|---|---|
| sherpa-onnx 预编译 Linux 动态库 | `~/.pub-cache/hosted/pub.dev/sherpa_onnx_linux-1.13.8/linux/x64/` | 有 `libsherpa-onnx-c-api.so`（5.12 MB）、`libsherpa-onnx-cxx-api.so`（261 KB）与同目录 `libonnxruntime.so`（27.0 MB）；`libsherpa-onnx-c-api.so` RPATH 为 `$ORIGIN`（[raw/sherpa-lib-deps.txt](raw/sherpa-lib-deps.txt)）；包根有 Apache-2.0 `LICENSE` | 库本体与随附 ORT 都在持久磁盘（非 `/tmp`），可作为 P4 候选；但 **pub-cache 包内没有头文件**，全盘搜索 `/usr/include` 与 home 常见目录也未找到 `c-api.h` 或 sherpa cxx 头文件 |
| 系统 ORT | `/usr/lib/x86_64-linux-gnu/libonnxruntime.so.1.21.0`、`libonnxruntime_providers_shared.so`、`libonnxruntime_providers_dnnl.so` | dpkg `libonnxruntime1.21` 1.21.0+dfsg-3deepin4，`libonnxruntime-dev` **未安装**，无 `/usr/include/onnxruntime`（[raw/headers-check.txt](raw/headers-check.txt)、[raw/dpkg-audio-pkgs.txt](raw/dpkg-audio-pkgs.txt)） | 系统 ORT 只有运行时库，无开发头文件，且 soname 为 `libonnxruntime.so.1`（1.21）；不能与 sherpa 预编译包内自带 ORT 盲目混链 |
| 本地 sherpa ORT 副本 | `ltvox-personal-voice/tools/asr/libonnxruntime.so.1.32.0` | 上游工作目录另存一份 ORT 1.32.0（[raw/ltvox-tools-assets.txt](raw/ltvox-tools-assets.txt)） | 机器上同时存在 1.21、1.32.0 及 sherpa 包自带版本共三套 ORT。**每个 ASR/KWS 工作进程必须只用一套自洽的 sherpa+ORT 组合**（固定 RPATH 到该组合目录、独立进程加载），不得通过全局 `LD_LIBRARY_PATH` 混入另一版本引发符号/ABI 崩溃（对应 docs/16 ORT ABI 风险） |

P4 构建输入需求：要从源码链接 `libsherpa-onnx-c-api.so` 或 `libsherpa-onnx-cxx-api.so`，DIIS 需要与库版本匹配的**官方头文件**（推荐在 P4 入口报批下载官方 `sherpa-onnx` 对应版本源码包仅取头文件，或源码构建固定版本并关闭自动拉取静态 ORT，避免 kit ADR-0002 记录过的 CMake 自动拉 ORT 与 GCC 12 ABI 冲突）。P0 未下载任何文件。

## ASR / KWS / VAD 模型权重本机盘点


| 模型类别 | 是否在本机持久盘 | 具体位置与构成（E4，[raw/asr-model-weights-wide.txt](raw/asr-model-weights-wide.txt)、[raw/model-weights-sha256.json](raw/model-weights-sha256.json)、[raw/model-and-audio-extra-checks.json](raw/model-and-audio-extra-checks.json)） |
|---|---|---|
| Chotu `models.conf` 期望的基线流式 Zipformer zh（14M，`asr/encoder.int8.onnx` + `decoder.onnx` + `joiner.int8.onnx`） | **未找到（重启清理 `/tmp` 后缺失）** | kit `docs/RUNBOOK.md` 指向 `/tmp/asr_ab/models/sherpa-onnx-streaming-zipformer-zh-14M-2023-02-23`，该目录已不存在；其他持久目录检索 `*zipformer*` 仅发现 3M/3.3M KWS 唤醒模型，无完整 14M ASR 三件套 |
| 流式 Zipformer 中英双语 transducer（`bilingual-zh-en-int8`） | **有，完整** | `ltvox-personal-voice/tools/asr/models/bilingual-zh-en-int8/`：int8 encoder（42,980,793 B）、decoder（3,486,740 B）、joiner（3,228,485 B）、`tokens.txt`（56,317 B）齐全，另有 fp32 版本及 `64/`、`96/` 子目录导出变体（子目录内 encoder 文件大小略有差异，P4 选用顶层默认目录即可，sha256 已记录） |
| 非流式 ASR 备选 | 有 | SenseVoice int8：`~/.local/share/ai-models/library/asr/funasr-sensevoice/int8/model.int8.onnx`（及 `~/.dsh/...` 副本）；Paraformer zh int8：`~/.local/share/ai-models/library/asr/funasr-paraformer-zh/int8/model.int8.onnx`；中英文标点 `funasr-punct-zh-en` int8；NVIDIA Parakeet TDT 0.6B v2 int8（英文为主）：`~/.paseo/models/...`。注：SenseVoice/Paraformer 为非流式模型，适合作 P4 离线对比基线，不宜单独承担低延迟流式 partial |
| KWS 唤醒模型（zh-en 3M，chunk-8） | 有，三件套齐 | `~/.config/Qwen Audio Agent/cache/models/wake-word/sherpa-onnx-kws-zipformer-zh-en-3M-2025-12-20/`：与 kit `models.conf` 的 kws 文件名完全一致的 int8 encoder、fp32 decoder、int8 joiner、`tokens.txt`、`keywords.txt` 均在（文件权限 0600，属主本人可读）。另有 `sherpa-onnx-kws-zipformer-wenetspeech-3.3M-2024-01-01` 在 `~/tmp/kws/`（注意 `~/tmp` 在用户 home 下非系统 tmpfs，但是否持久须由用户确认） |
| Silero VAD | 有 | `~/.dsh/speech-to-text/sensevoice/models/silero/silero_vad.onnx`（1,807,522 字节）。注意 kit `models.conf` 注释写 Silero 为 629 KB，本机这份约 1.8 MB，**版本/窗口参数可能不同**，P4 使用前必须核对采样率与窗口样本数（16 kHz 下 512 样本） |
| LtVox TTS 模型 blob | **全部存在** | `ltvox-esp32c3/models/speech16.lex`（1,278,993 B）、`u16/acoustic.shared`（867,820 B）、`u16/vocoder16.bin`（135,792 B）、`u16/01.spk`/`02.spk`/`03.spk`（各 12,784 B），SHA-256 全部记录于 [raw/model-weights-sha256.json](raw/model-weights-sha256.json) |

OQ-12 相关的「基线 Zipformer zh 14M 权重缺失」不是阻塞性架构问题：本机已有完整流式双语 Zipformer（`bilingual-zh-en-int8`）可作首选候选立即在 P4 评测，同时若用户希望复现 kit ADR-0002 的 CER 13.57% / 32.11% 基线，可在 P4 入口按外部资源授权表报批下载 14M 模型到持久模型目录（不得放 `/tmp`）。

## 其他运行时源码观察


- kit 有 `runtime/cloud/openai_compat.cpp/.hpp`、`state_machine.cpp`、`runtime/turn/barge_guard.hpp`、`turn_engine.hpp` 等九状态机与打断实现（E2：[raw/kit-resident-grep.txt](raw/kit-resident-grep.txt)）。其中 `runtime/cloud/adapter.hpp` 的 `cancel(request_id)` 默认实现返回 `false`，注释写明「不能取消时返回 false」，且 adapter 注释为「no token streaming; cancellation is abort-and-discard」。
- 对 DIIS 的启示：kit 的云端适配器假设与 DIIS 不同（DIIS 的 LLM 走 Magpie OpenAI 兼容 SSE 流式、且按 ADR-014 模型无默认；TTS/播放层 barge-in 取消与 Agent 任务取消严格解耦，插话/TTS 取消**绝不发** ACP `session/cancel`）。因此 DIIS 只借鉴其「播放层取消 vs 推理层取消分离」的设计思想，不直接绑定 kit 的 `state_machine` 类。

## OQ-02 正式回答摘要


- Chotu 接口契约、LtVox TTS 流式与取消能力：**已查清**（同步流式回调 16 kHz 单声道 PCM16；sink 返回非零中止并返回 `-15`；未加载/无效模型 `-14`；`request_id` 被封装层忽略；同进程共享全局 arena 与全局指针，必须独立进程运行）。
- 许可证：**部分受限**——LtVox 上游引擎源码为 Apache-2.0（许可清晰）；Chotu kit 仓库根目录无 `LICENSE` 文件，默认保留所有权利，且工作区有未提交修改（详见 [03-依赖与许可证报告](03-DEPENDENCY-AND-LICENSE-REPORT.md)）。因此 DIIS 只把 Chotu 当外部参考与只读符号事实来源，不复制其源码进本仓库；TTS 直接基于 Apache-2.0 的 LtVox 上游源码编译自有进程。
- 模型与构建可用性：LtVox 三个权重与三个说话人文件齐全；流式 ASR 有完整 `bilingual-zh-en-int8` 可用，但 kit 默认 14M ASR 权重与 `/tmp/g2` sherpa 构建已随 `/tmp` 清空而丢失，且 sherpa 预编译库缺头文件——已作为 P4 前置输入与风险如实交接（见 [06-项目基线](06-PROJECT-BASELINE.md) 与 RK-14）。
