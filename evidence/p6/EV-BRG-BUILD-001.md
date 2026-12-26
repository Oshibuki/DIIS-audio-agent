# EV-BRG-BUILD-001 P6-V3 WebRTC APM 源码构建、许可证/版本登记与进程内适配器（#72，非 TEST ID）

> 文档版本 0.3.0 ｜ 状态：Draft ｜ 更新：2026-12-26 ｜ [索引](../../docs/00-DOCUMENT-INDEX.md)

**目录**：[范围](#范围) · [版本与许可证登记](#版本与许可证登记) · [构建脚本与产物登记](#构建脚本与产物登记) · [构建开关与拒配](#构建开关与拒配) · [进程内适配器行为（E3）](#进程内适配器行为e3) · [验证记录](#验证记录) · [结论与诚实边界](#结论与诚实边界)

## 范围

工单 #72（P6-V3）路线 A：`libwebrtc-audio-processing` 源码构建到持久盘（Q1 预批：免 sudo、pin 版本、不写系统目录、禁 `/tmp`）、BSD-3-Clause 与版本/产物 SHA-256 登记、`DIIS_BUILD_AEC` 默认 OFF + pkg-config 接缝与拒配，以及进程内 WebRTC APM 适配器（AEC3 + 内建 VAD，冻结 `AECProvider` 接口，48 kHz / 2 ch / 480 samples / 1920 B）与合成信号冒烟单测。

非范围：`TEST-BRG-001..010` 的 PASS 判定（001–003、007–010 归目标机 E4 与 P6.5/harness 切片）；OQ-07 双路线 POC 终裁与 `DEC-P6` 阈值标定（能量双阈值/ERLE 收敛门在本切片为可配置临时默认值，标注待标定）；PipeWire `module-echo-cancel` 路线 B；`docs/11`/验收矩阵状态回填。

## 版本与许可证登记

上游源码未 vendor 入仓库；只读 tarball 与产物全部位于仓库外持久盘 `${XDG_DATA_HOME:-$HOME/.local/share}/diis/deps/webrtc-audio-processing/`。

| 组件 | 版本 / tag | 固定提交 | 源码 / 补丁 URL | SHA-256 | 许可证 |
|---|---|---|---|---|---|
| libwebrtc-audio-processing | 1.3 / `v1.3` | `8e258a1933d405073c9e6465628a69ac7d2a1f13` | `https://gitlab.freedesktop.org/pulseaudio/webrtc-audio-processing/-/archive/v1.3/webrtc-audio-processing-v1.3.tar.gz` | 源码 tarball `b04404884e705464c1a2da0d5036ae0fc02d87ed150faa7da4536c99d6966660` | **BSD-3-Clause**（上游 `COPYING` sha256 `9b79539028e216e813e152d45f5c1ed5fdd0554426ad50270fb03134e7082dac`；`webrtc/LICENSE` sha256 `ab00a482b6a3902e40211b43c5d0441962ea99b6cc7c25c0f243fa270b78d482`） |
| abseil-cpp（meson wrap 捆绑） | 20230125.1（wrapdb patch `20230125.1-4`） | — | 源码 `https://github.com/abseil/abseil-cpp/archive/20230125.1.tar.gz`；补丁 `https://wrapdb.mesonbuild.com/v2/abseil-cpp_20230125.1-4/get_patch` | 源码 `81311c17599b3712069ded20cca09a62ab0bf2a89dfa16993786c8782b7ed145`；补丁 `112ee72052049d930396c2778fc1c6e184137905dd75d60a97dcfc386426610d` | **Apache-2.0**（安装副本 `abseil-cpp-LICENSE` sha256 `c79a7fea0e3cac04cd43f20e7b648e5a0ff8fa5344e644b0ee09ca1162b62747`） |

许可证登记落点：构建脚本把上游 `COPYING`、`webrtc/LICENSE` 与 abseil `LICENSE` 复制到持久盘 prefix 的 `install/share/doc/webrtc-audio-processing/{COPYING,webrtc-LICENSE,abseil-cpp-LICENSE}`，并在 `install/share/diis/webrtc-audio-processing/BUILD-INFO.json` 中登记版本、源码/补丁 SHA-256、许可证名与许可证文件 SHA-256；本记录与 `docs/13` 台账同步登记。构建工具 meson 1.5.1 以 `python3 -m venv` 安装在 prefix 内 `tools/mesonenv/`（不写系统目录、不需要 sudo、不安装系统包）。

## 构建脚本与产物登记

脚本：`scripts/acceptance/webrtc-audio-processing-build.sh`（入口 `npm run aec:build`；校验入口 `scripts/acceptance/webrtc-audio-processing-build.sh --check` / `npm run aec:check`）。

- 默认 prefix：`${XDG_DATA_HOME:-$HOME/.local/share}/diis/deps/webrtc-audio-processing/`（Python ≥3.12 的 pip/venv 与 meson 均只写该 prefix）；脚本显式拒绝 `/tmp`、`/var/tmp`、`/` 与 `$HOME` 作为 prefix。
- 可复现要素：源码 tarball SHA-256 下载后先校验；abseil-cpp 源码与 wrapdb 补丁由 meson wrap 按固定哈希下载并在构建后再次校验；meson 版本固定 1.5.1；固定选项 `-Dprefix=<persistent>/install -Dbuildtype=release --wrap-mode=default`；不联网重跑时复用已缓存 tarball/wrap 源，`--check` 不联网即可校验安装完整性。
- 源码树只读使用；产物只写 `<prefix>/build` 与 `<prefix>/install`，不写仓库、不写系统目录、不写 `/tmp`。
- 安装布局：头文件 `install/include/webrtc-audio-processing-1/` 与捆绑 absl 头 `install/include/absl/`；库 `install/lib/x86_64-linux-gnu/libwebrtc-audio-processing-1.so.3`（sha256 `4bfa02c4ccdf6e31c7ed53c13e66bf78a1df68061f9254c8d02d6c42c6af6401`）；许可证与 `BUILD-INFO.json` 如上。
- pkg-config 接缝：上游 meson 产出 `webrtc-audio-processing-1.pc`；脚本另生成 Debian 风格别名 `libwebrtc-audio-processing-1.pc`（docs/22 指定的 pkg-config 名），并在 `Cflags` 中补 `-I${includedir}` 以覆盖捆绑的 absl 头（上游 `.pc` 只给 `-I${includedir}/webrtc-audio-processing-1`，而本构建把 absl 头装到 `include/absl`）。两个 `.pc` 均登记在 `BUILD-INFO.json`。

## 构建开关与拒配

- `native/CMakeLists.txt` 新增 `option(DIIS_BUILD_AEC ... OFF)`（默认 OFF，命名/默认值同构 `DIIS_BUILD_LTVOX_TTS`）。默认 OFF 构建不调用 `pkg_check_modules(libwebrtc-audio-processing-1)`、不编译 `aec_engine_apm.cpp`、不链接任何 WebRTC 库；CI 在 OFF 下零 WebRTC 依赖。
- ON 时 `native/audio-worker/CMakeLists.txt` 调用 `aec_apm.cmake::diis_validate_webrtc_aec_prefix`（同构 P5 `LTVOX_UPSTREAM_DIR` 强校验先例），以下任一情况 configure 明确 `FATAL_ERROR` 拒配，不降级、不回落系统库：
  1. prefix 为空 / 不存在；2. prefix（规范化或 realpath）位于 `/tmp` 或 `/var/tmp`；3. `BUILD-INFO.json` 缺失或非法；4. 版本不是 `1.3`；5. 源码 SHA-256 不匹配 pin；6. 许可证不是 BSD-3-Clause 或 `COPYING` 文本不是 BSD-3-Clause；7. 头文件/库/`.pc`/许可证文件缺失；8. 安装库 sha256 与 manifest 不符（不完整或篡改安装）；9. `pkg-config --modversion libwebrtc-audio-processing-1` 解析失败或版本不是 `1.3`。
- 通过校验后 `pkg_check_modules(... REQUIRED IMPORTED_TARGET libwebrtc-audio-processing-1)`，pkg-config 指向持久盘 prefix；`diis_aec_apm_tests` 以 `BUILD_RPATH` 固定到持久盘 `libdir`，运行时 `ldd` 不落入系统 `/usr/lib/.../libwebrtc-audio-processing-1.so.3`。
- 拒配回归测试：ctest `diis_aec_apm_reject_tests`（默认 OFF 也注册、无 WebRTC 依赖、仅用构建目录内一次性 fixture）覆盖 10 类拒配 + 1 例阳性对照，共 11 用例（含空 prefix、`/tmp`、不存在、缺 manifest、版本不符、源码 SHA 不符、产物 SHA 不符、许可证不符、缺 `.pc`、pkg-config 版本不符）。
- 启动/构造拒配：`ApmAecProvider::create(config, &error)` 对非法配置（无反滞回阈值、越域能量阈值、0 帧窗口、超时小于收敛窗、超界退化阈值、非有限数）返回 `nullptr` 并给出错误；APM 创建/初始化失败不是静默降级：适配器进入 `available()==false`，后续每条观测报 `health=UNAVAILABLE`（冻结健康映射要求）。

## 进程内适配器行为（E3）

实现：`native/audio-worker/core/aec_engine_apm.{h,cpp}`（`DIIS_BUILD_AEC=ON` 编译为 `diis_aec_apm`，链接 `PkgConfig::DIIS_WEBRTC_APM` 与 `diis_audio_core`）。实现冻结 `AECProvider`（`id()=="webrtc-apm"`、`pushReference`、`process`、`reset`），帧几何严格限定 48 kHz / 2 ch / s16le / 480 samples / 1920 B（不匹配帧拒绝并计数 `rejected_frames`）。

- **引擎配置**：WebRTC `AudioProcessing`，AEC3 回声消除（`echo_canceller.enabled=true`, `mobile_mode=false`）、内建 VAD（`voice_detection.enabled=true`，读 `AudioProcessingStats.voice_detected`）、高通；关闭 NS/AGC/瞬态抑制；`multi_channel_capture/render=true`。
- **health 映射**（`docs/22` 路线 A + `docs/05` AEC 状态机）：初始化失败 → `UNAVAILABLE`（每帧透传 capture、`near_end=UNKNOWN`）；首帧/首次参考附加前为 `UNAVAILABLE`，首帧（或首次参考）→ `ADAPTING`；`processed_frames_since_reset >= min_converged_frames` 且 APM 报告 `echo_return_loss_enhancement >= min_erle_db` → `CONVERGED`；未收敛达 `convergence_timeout_frames=1000`（10 s，docs/05「收敛 10 s 否则 DEGRADED」）或 APM 报告 `divergent_filter_fraction` / `residual_echo_likelihood_recent_max` 超阈值 → `DEGRADED`（锁存至 reset）；`reset(reason)` 重初始化 APM、回 `ADAPTING`。
- **generation 与 reset 作废**：`reverse_generation` 从参考帧 `header.generation` 取最大值（单源自 P5 `playback_generation`）；`reset(reason)` 令 `reverse_generation += 1`，此后旧代次参考帧被拒收（`stale_reference_frames`），reset 前的旧证据在新 `reverse_generation` 下经冻结门控 `decideBargeIn` 得 `REVERSE_GENERATION_MISMATCH`（`interrupt=false`）；新代次参考帧推进证据代次并使上一代参考帧变为 stale。
- **near_end 双源融合**（`docs/22` §采集侧）：APM VAD + cleaned 流能量迟滞检测（默认进 `-40 dBFS` / 出 `-50 dBFS`，临时默认待 POC `DEC-P6` 标定）；两源一致且活跃 → `NEAR_END`（`near_end_duration_ms` 每 10 ms 帧累加，非 `NEAR_END` 归零）；一致且静默 → 参考流近期活跃则 `ECHO_ONLY`，否则 `SILENCE`；不一致 → `UNKNOWN`（保守）。`reference_gap` 在适配器恒为 `false`（由 V2 `ReferenceGapDetector`/组合层提供）。
- 合成回声冒烟（`diis_aec_apm_tests` 6 例，确定性合成信号）：纯回声段 cleaned 输出相对 capture 实测下降低于 -10 dB 门限（实测约 30 dB 量级）；近端 300/700 Hz 语音叠加段输出相对输入衰减 < 6 dB 且显著高于纯回声输出（近端通过），同时观测到 `NEAR_END` 且连续时长 ≥150 ms；四值 `NEAR_END/ECHO_ONLY/SILENCE/UNKNOWN`、health 五条迁移与 reset 旧代证据作废均有公开行为断言。

## 验证记录

| 命令 | 结果 |
|---|---|
| `scripts/acceptance/webrtc-audio-processing-build.sh`（默认 prefix） | exit 0；库 sha256 `4bfa02c4…af6401`；manifest 写入持久盘 |
| `scripts/acceptance/webrtc-audio-processing-build.sh --check` | `OK prefix=…/webrtc-audio-processing/install version=1.3` |
| `cmake -S native -B build/native-aec -G Ninja -DDIIS_BUILD_AEC=ON` | configure 成功；输出 `WebRTC APM 1.3 from …/webrtc-audio-processing/install` |
| `ctest --test-dir build/native-aec --timeout 300 --output-on-failure` | 15/15 PASS，含 `diis_aec_apm_reject_tests`（3.13 s）与 `diis_aec_apm_tests`（0.18 s，6 例 0 失败） |
| `ldd build/native-aec/audio-worker/diis_aec_apm_tests` | `libwebrtc-audio-processing-1.so.3 => …/webrtc-audio-processing/install/lib/x86_64-linux-gnu/…`（非系统库） |
| ON + `/tmp` prefix / 不存在 prefix | configure exit 1，分别报「under /tmp or /var/tmp」与「does not exist」 |
| `npm run test:native:model-services`（默认 `DIIS_BUILD_AEC=OFF`） | 17/17 PASS（含 `diis_aec_apm_reject_tests`；无 WebRTC 依赖） |
| `npm run check` | exit 0；lint / lint:python / typecheck / test:unit / test:python 全绿，`validate.py` `TOTAL_FAIL 0` |

## 结论与诚实边界

- 源码构建（Q1 预批）已在目标机执行成功：pin v1.3、tarball/abseil/install 产物 SHA-256 登记，BSD-3-Clause（含捆绑 abseil Apache-2.0）许可证文本与 manifest 落持久盘 prefix，免 sudo、无系统安装、无 `/tmp` 产物。
- `DIIS_BUILD_AEC` 默认 OFF 且 CI/默认 native 全套无 WebRTC 依赖；ON 时缺产物/坏路径/版本或哈希不符/许可证缺失/pkg-config 失败均 configure 拒配；适配器非法配置构造拒配；APM 初始化失败按冻结语义映射 `UNAVAILABLE`。
- 适配器冻结接口、帧几何、health 映射、reset 旧代作废、near_end 四值双源融合与合成回声冒烟（ERLE 下降 + 近端通过）均由 `diis_aec_apm_tests` 公开行为断言覆盖。
- 以上冒烟为 **E3** 合成信号断言，不构成 `TEST-BRG-001..010` 任何 PASS，也不产出 E4 物理 ERLE/延迟数字；仅证明目标机持久盘 ON 构建与进程内适配器行为成立。
