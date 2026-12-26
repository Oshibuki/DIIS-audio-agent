# DIIS 0.3 native 构建根配置（P1.3 冻结布局与构建规则）
# 规则：
# - 仅 C++20；所有源码路径与模型/依赖路径经缓存变量或 pkg-config 定位，禁止硬编码 /home/<user> 绝对路径。
# - 同一目标只能链接一套自洽 sherpa-onnx + ONNX Runtime；模型与依赖禁放 /tmp。
# - 不复制/不编译 Chotu kit 的 ltVox 封装 TU（无 LICENSE）；TTS 服务只编译 DIIS 自有桥接 TU + Apache-2.0 LtVox 上游源码（pin 811d669）。
cmake_minimum_required(VERSION 3.22)
project(diis_native VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

# P3/P4/P5 在各自阶段实现模块并开启对应子目录（P1 只冻结骨架，不编译业务目标）：
#   common/ipc/                 -> diis_ipc（内部静态库，P3）
#   audio-worker/               -> diis-audio-worker（P3，PipeWire/Playback/AEC）
#   services/asr/               -> diis-asr-service（P4，独立进程单一 sherpa+ORT ABI）
#   services/tts-ltvox/         -> diis-tts-ltvox-service（P5，自有桥接 TU + LtVox 上游）
enable_testing()

option(DIIS_BUILD_AUDIO_WORKER "Build diis-audio-worker portable core (P3)" ON)
option(DIIS_BUILD_PIPEWIRE_BACKEND "Build PipeWire device backend (target device only)" OFF)
option(DIIS_BUILD_MODEL_SERVICES "Build model service binaries (P4/P5)" OFF)
option(DIIS_BUILD_SHERPA_ASR "Build sherpa-onnx streaming engine (target device only)" OFF)
option(DIIS_BUILD_SHERPA_SELFCHECK "Build standalone sherpa-onnx self-check binary (target device only, P4-V6)" OFF)
option(DIIS_BUILD_LTVOX_TTS "Build LtVox real TTS engine from the pinned upstream checkout (target device only)" OFF)
option(DIIS_BUILD_LTVOX_SELFCHECK "Build standalone LtVox upstream self-check binary (target device only, P5-V5)" OFF)
option(DIIS_BUILD_AEC "Build in-process WebRTC APM AEC adapter from the pinned persistent-prefix source build (target device only, P6-V3)" OFF)

if(DIIS_BUILD_AUDIO_WORKER OR DIIS_BUILD_MODEL_SERVICES)
  add_subdirectory(common/ipc)
  add_subdirectory(common/frame_ring)
  # Provides SharedRing / FrameRing ownership used by the ASR data plane.
  add_subdirectory(audio-worker)
endif()

if(DIIS_BUILD_MODEL_SERVICES)
  add_subdirectory(services/asr)
  # P5 skeleton with FakeTtsEngine; the real engine needs DIIS_BUILD_LTVOX_TTS=ON
  # plus a validated LTVOX_UPSTREAM_DIR pin (services/tts-ltvox/CMakeLists.txt).
  add_subdirectory(services/tts-ltvox)
endif()

# Independent target-device ABI/inference self-check (P4-V6 #44); does not
# pull in diis-asr-service or the frozen IPC/data-plane stack.
if(DIIS_BUILD_SHERPA_SELFCHECK)
  add_subdirectory(services/asr/selfcheck)
endif()
