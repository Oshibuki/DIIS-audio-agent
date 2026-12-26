# diis-tts-ltvox-service (P5): independent local TTS process (docs/20).
# DIIS_BUILD_LTVOX_TTS stays OFF by default so CI and the sandbox compile the
# service skeleton with FakeTtsEngine only — zero upstream sources, zero model
# weights, zero PipeWire dependency. The real LtVoxEngine translation unit is
# owned by the engine slices; this switch already guards its upstream pin.

add_library(diis_tts_core STATIC
  connection.cpp
  fake_engine.cpp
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

add_executable(diis_tts_tests tests/tts_tests.cpp)
target_include_directories(diis_tts_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../tests)
target_link_libraries(diis_tts_tests PRIVATE diis_tts_core)
add_test(NAME diis_tts_tests COMMAND diis_tts_tests)

if(DIIS_BUILD_LTVOX_TTS)
  set(_ltvox_upstream_dir "${LTVOX_UPSTREAM_DIR}")
  if(_ltvox_upstream_dir STREQUAL "")
    set(_ltvox_upstream_dir "$ENV{LTVOX_UPSTREAM_DIR}")
  endif()
  set(_ltvox_pin "811d669b07eebcf96c9ad2b72fa022823eeef1c5")
  if(_ltvox_upstream_dir STREQUAL "")
    message(FATAL_ERROR
      "DIIS_BUILD_LTVOX_TTS=ON requires LTVOX_UPSTREAM_DIR pointing at the pinned "
      "ltvox-esp32c3 checkout (git commit ${_ltvox_pin}). Pass "
      "-DLTVOX_UPSTREAM_DIR=<path> or export LTVOX_UPSTREAM_DIR. An unvalidated "
      "or vendored upstream copy must never reach the binary (docs/20 "
      "§上游 pin 与路径强校验).")
  endif()
  if(NOT IS_DIRECTORY "${_ltvox_upstream_dir}/models/u16"
     OR NOT EXISTS "${_ltvox_upstream_dir}/models/speech16.lex")
    message(FATAL_ERROR
      "LTVOX_UPSTREAM_DIR='${_ltvox_upstream_dir}' is not an ltvox-esp32c3 "
      "checkout: models/u16/ or models/speech16.lex is missing.")
  endif()
  if(NOT IS_DIRECTORY "${_ltvox_upstream_dir}/.git")
    message(FATAL_ERROR
      "LTVOX_UPSTREAM_DIR='${_ltvox_upstream_dir}' has no .git; tarball "
      "snapshots are refused — the pin must be a real git checkout.")
  endif()
  find_program(GIT_EXECUTABLE git)
  if(NOT GIT_EXECUTABLE)
    message(FATAL_ERROR "LTVOX_UPSTREAM_DIR pin check requires git; not found on PATH.")
  endif()
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
    WORKING_DIRECTORY "${_ltvox_upstream_dir}"
    OUTPUT_VARIABLE _ltvox_head OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE _ltvox_rc)
  if(NOT _ltvox_rc EQUAL 0)
    message(FATAL_ERROR "git rev-parse HEAD failed in LTVOX_UPSTREAM_DIR='${_ltvox_upstream_dir}'.")
  endif()
  if(NOT _ltvox_head STREQUAL _ltvox_pin)
    message(FATAL_ERROR
      "LTVOX_UPSTREAM_DIR HEAD is '${_ltvox_head}' but must equal pin "
      "'${_ltvox_pin}' (docs/20 §上游 pin 与路径强校验).")
  endif()
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" status --porcelain -- main/engine/
    WORKING_DIRECTORY "${_ltvox_upstream_dir}"
    OUTPUT_VARIABLE _ltvox_dirty OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(NOT _ltvox_dirty STREQUAL "")
    message(FATAL_ERROR
      "LTVOX_UPSTREAM_DIR='${_ltvox_upstream_dir}' has uncommitted changes "
      "under main/engine/; the pinned checkout must be clean.")
  endif()
  # Upstream is read-only from here on; engine sources compile in a later P5 slice.
  message(STATUS
    "DIIS_BUILD_LTVOX_TTS=ON: upstream pin ${_ltvox_head} validated at "
    "${_ltvox_upstream_dir}; building the skeleton with FakeTtsEngine for now.")
endif()
