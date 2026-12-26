# diis-tts-ltvox-service (P5): independent local TTS process (docs/20).
# DIIS_BUILD_LTVOX_TTS stays OFF by default so CI and the sandbox compile the
# service skeleton with FakeTtsEngine only — zero upstream sources, zero model
# weights, zero PipeWire dependency. With ON (target device, issue #60) the
# pinned upstream engine sources (Apache-2.0, ltvox-esp32c3) compile in place
# from a read-only checkout via DIIS-owned CMake, plus the DIIS bridge TUs.

add_library(diis_tts_core STATIC
  connection.cpp
  fake_engine.cpp
  resampler.cpp
  ring_layout.cpp
  service.cpp
  service_wire.cpp
  session.cpp
)
target_include_directories(diis_tts_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(diis_tts_core PUBLIC diis_ipc diis_audio_core)
find_package(Threads REQUIRED)
target_link_libraries(diis_tts_core PUBLIC Threads::Threads)
target_compile_features(diis_tts_core PUBLIC cxx_std_20)

add_executable(diis-tts-ltvox-service main.cpp)
target_link_libraries(diis-tts-ltvox-service PRIVATE diis_tts_core)

add_executable(diis_tts_tests tests/tts_tests.cpp tests/resampler_tests.cpp)
target_include_directories(diis_tts_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../tests)
target_link_libraries(diis_tts_tests PRIVATE diis_tts_core)
add_test(NAME diis_tts_tests COMMAND diis_tts_tests)

# ---- LTVOX_UPSTREAM_DIR strong validation ---------------------------------
# Rejection tests (issue #60): non-pin HEAD / dirty main/engine/ / no .git
# each refuse configuration, plus a clean-fixture positive control. Runs on
# throwaway git fixtures only — never touches the real checkout — so it is
# registered unconditionally (default OFF builds regress-guard it too).
include(${CMAKE_CURRENT_LIST_DIR}/ltvox_upstream.cmake)
find_program(DIIS_GIT_EXECUTABLE git)
if(DIIS_GIT_EXECUTABLE)
  add_test(NAME diis_tts_ltvox_reject_tests
    COMMAND ${CMAKE_COMMAND}
      -DMODULE=${CMAKE_CURRENT_LIST_DIR}/ltvox_upstream.cmake
      -DPROJECT=${CMAKE_CURRENT_LIST_DIR}/selfcheck/upstream-probe
      -DGIT_EXECUTABLE=${DIIS_GIT_EXECUTABLE}
      -DWORK=${CMAKE_CURRENT_BINARY_DIR}/ltvox-reject-work
      -P ${CMAKE_CURRENT_LIST_DIR}/selfcheck/ltvox-upstream-reject-test.cmake)
endif()

# ---- real engine (target device only) --------------------------------------
if(DIIS_BUILD_LTVOX_TTS)
  set(_ltvox_upstream_dir "${LTVOX_UPSTREAM_DIR}")
  if(_ltvox_upstream_dir STREQUAL "")
    set(_ltvox_upstream_dir "$ENV{LTVOX_UPSTREAM_DIR}")
  endif()
  diis_validate_ltvox_upstream(UPSTREAM_DIR "${_ltvox_upstream_dir}"
                               PIN ${DIIS_LTVOX_UPSTREAM_PIN}
                               GIT ${DIIS_GIT_EXECUTABLE})
  set(_ltvox_engine_dir "${_ltvox_upstream_dir}/main/engine")

  # Upstream is read-only: sources compile from the pinned checkout, objects
  # land exclusively under this build tree (acceptance: identical upstream
  # git status snapshots around the whole build). Minimal portable source set
  # per linker need (docs/20 §上游引用): live8 + stream8 + text8. Macros:
  # stream8.cpp #errors without CH8_RING and CH8_DMA_FRAMES=1; CH8_C3_TILES
  # selects the portable tiling decoder units (quad32.inc supplies affine4
  # that core/voice16.h references unconditionally). The CH8_C3_* fast-path
  # macros tied to ESP32-C3 instructions (NORM/DOT/PACK/STAGED/FLOW) stay off.
  add_library(diis_ltvox_engine STATIC
    ${_ltvox_engine_dir}/live8.cpp
    ${_ltvox_engine_dir}/stream8.cpp
    ${_ltvox_engine_dir}/text8.cpp
  )
  target_include_directories(diis_ltvox_engine SYSTEM PUBLIC ${_ltvox_engine_dir})
  # esp_timer.h host shim (steady_clock microseconds) for upstream references.
  target_include_directories(diis_ltvox_engine PUBLIC ${CMAKE_CURRENT_LIST_DIR}/ltvox_host_shim)
  target_compile_definitions(diis_ltvox_engine PUBLIC
    CH8_RING CH8_DMA_FRAMES=1 CH8_C3_TILES)
  target_compile_features(diis_ltvox_engine PUBLIC cxx_std_20)
  # Numerics flags the upstream firmware build requires for defined behavior.
  target_compile_options(diis_ltvox_engine PRIVATE -O3 -fwrapv -fno-strict-aliasing
                                                   -fno-delete-null-pointer-checks)

  # DIIS-owned bridge + engine: speaker tables, blob loading/validation and
  # the ITtsEngine adapter (no upstream or kit code copied).
  add_library(diis_ltvox_bridge STATIC ltvox_bridge.cpp ltvox_engine.cpp)
  target_include_directories(diis_ltvox_bridge PUBLIC ${CMAKE_CURRENT_LIST_DIR})
  target_link_libraries(diis_ltvox_bridge PUBLIC diis_ltvox_engine)
  target_compile_definitions(diis_ltvox_bridge PRIVATE
    DIIS_LTVOX_UPSTREAM_PIN="${DIIS_LTVOX_UPSTREAM_HEAD}")
  target_compile_features(diis_ltvox_bridge PUBLIC cxx_std_20)

  target_link_libraries(diis_tts_core PUBLIC diis_ltvox_bridge)
  target_compile_definitions(diis_tts_core PRIVATE DIIS_TTS_HAS_LTVOX=1)

  message(STATUS
    "DIIS_BUILD_LTVOX_TTS=ON: LtVox engine from ${_ltvox_upstream_dir} "
    "@ ${DIIS_LTVOX_UPSTREAM_HEAD} (Apache-2.0 upstream, read-only; models "
    "stay on disk and are never embedded — runtime paths via --model-dir etc.)")

  if(DIIS_BUILD_LTVOX_SELFCHECK)
    add_subdirectory(selfcheck)
  endif()
endif()
