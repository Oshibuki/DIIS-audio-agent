add_library(diis_audio_core STATIC
  core/fake_device_backend.cpp
  core/capture_pipeline.cpp
  core/shared_ring.cpp
  core/audio_clock.cpp
  core/audio_source.cpp
  core/playback_controller.cpp
  core/playback_driver.cpp
  core/aec_reference_tap.cpp
  core/aec_reference_gap.cpp
  core/aec_observation.cpp
  core/aec_decision.cpp
  core/fake_aec_provider.cpp
  core/aec_engine_pw_probe.cpp
  core/playback_drain_gate.cpp
  core/playback_control.cpp
  core/aec_near_end.cpp
  core/barge_in_state_machine.cpp
  core/barge_in_engine.cpp
  core/loopback_silence_monitor.cpp
)
target_include_directories(diis_audio_core PUBLIC core)
target_link_libraries(diis_audio_core PUBLIC diis_frame_ring)
target_compile_features(diis_audio_core PUBLIC cxx_std_20)

add_executable(diis_audio_core_tests tests/core_tests.cpp)
target_include_directories(diis_audio_core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_audio_core_tests PRIVATE diis_audio_core)
add_test(NAME diis_audio_core_tests COMMAND diis_audio_core_tests)

add_executable(diis_shared_ring_tests tests/shared_ring_tests.cpp)
target_include_directories(diis_shared_ring_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_shared_ring_tests PRIVATE diis_audio_core diis_ipc)
add_test(NAME diis_shared_ring_tests COMMAND diis_shared_ring_tests)

add_executable(diis_clock_tests tests/clock_tests.cpp)
target_include_directories(diis_clock_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_clock_tests PRIVATE diis_audio_core)
add_test(NAME diis_clock_tests COMMAND diis_clock_tests)

add_executable(diis_aud_tests tests/aud_tests.cpp)
target_include_directories(diis_aud_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_aud_tests PRIVATE diis_audio_core)
add_test(NAME diis_aud_tests COMMAND diis_aud_tests)

add_executable(diis_source_tests tests/source_tests.cpp)
target_include_directories(diis_source_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_source_tests PRIVATE diis_audio_core)
add_test(NAME diis_source_tests COMMAND diis_source_tests)

add_executable(diis_playback_tests tests/playback_tests.cpp)
target_include_directories(diis_playback_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_playback_tests PRIVATE diis_audio_core)
add_test(NAME diis_playback_tests COMMAND diis_playback_tests)

add_executable(diis_playback_cli cli/playback_cli.cpp)
target_link_libraries(diis_playback_cli PRIVATE diis_audio_core)

# Issue #75 (P6-V6): minimal StopReceipt control-plane UDS server (query +
# explicit stop event delivery). PipeWire-free demo/session driver; real
# audio-worker composition arrives with the P6 harness.
add_executable(diis_playback_control_server cli/playback_control_server.cpp)
target_link_libraries(diis_playback_control_server PRIVATE diis_audio_core diis_ipc)

# Issue #62 (P5-V7): backpressure/generation driver core — PipeWire-free so CI
# can exercise waterline gating, generation filtering and stop semantics.
add_executable(diis_playback_driver_tests tests/playback_driver_tests.cpp)
target_include_directories(diis_playback_driver_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_playback_driver_tests PRIVATE diis_audio_core)
add_test(NAME diis_playback_driver_tests COMMAND diis_playback_driver_tests)

# Issue #71 (P6-V2): AEC reference signal chain — write-out tee, reference
# generation invalidation and Reference Gap detection (PipeWire-free, CI).
add_executable(diis_aec_reference_tests tests/aec_reference_tests.cpp)
target_include_directories(diis_aec_reference_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_aec_reference_tests PRIVATE diis_audio_core)
add_test(NAME diis_aec_reference_tests COMMAND diis_aec_reference_tests)

# Issue #73 (P6-V4): route B PipeWire module-echo-cancel POC adapter
# (frozen AECProvider contract, estimated health annotation, single-source
# energy near-end, runtime lifecycle seam). PipeWire-free and device-free:
# the production control shells out to pactl; E3 tests inject a fake control.
add_executable(diis_aec_pw_probe_tests tests/aec_pw_probe_tests.cpp)
target_include_directories(diis_aec_pw_probe_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_aec_pw_probe_tests PRIVATE diis_audio_core)
add_test(NAME diis_aec_pw_probe_tests COMMAND diis_aec_pw_probe_tests)

# Issue #70 (P6-V1): engine-agnostic barge-in gate + Fake AEC adapter
# (TEST-BRG-004/005/006, E3/CI; PipeWire-free and WebRTC-free).
add_executable(diis_aec_tests tests/aec_tests.cpp)
target_include_directories(diis_aec_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_aec_tests PRIVATE diis_audio_core)
add_test(NAME diis_aec_tests COMMAND diis_aec_tests)

# Issue #74 (P6-V5): sink fast-drain cutoff mode — PipeWire-free ledger
# identity (submitted = written + stale + unwritten), drain zero-fill
# classification and synthetic-clock silence latency bound.
add_executable(diis_playback_cutoff_tests tests/playback_cutoff_tests.cpp)
target_include_directories(diis_playback_cutoff_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_playback_cutoff_tests PRIVATE diis_audio_core)
add_test(NAME diis_playback_cutoff_tests COMMAND diis_playback_cutoff_tests)

# Issue #75 (P6-V6): minimal StopReceipt fields/idempotence/monotonicity,
# separate physical-silence record and control-plane status degradation.
add_executable(diis_playback_receipt_tests tests/playback_receipt_tests.cpp)
target_include_directories(diis_playback_receipt_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_playback_receipt_tests PRIVATE diis_audio_core)
add_test(NAME diis_playback_receipt_tests COMMAND diis_playback_receipt_tests)

# Issue #76 (P6-V7): capture-side near-end detection (energy + dual-source
# fusion), docs/05 Barge-in state machine (DISARMED/ARMED/CANDIDATE/STOPPING/
# SILENT), full five-field AecObservation production and end-to-end Fake AEC
# barge-in (E3/CI; PipeWire-free and WebRTC-free).
add_executable(diis_barge_in_tests tests/barge_in_engine_tests.cpp)
target_include_directories(diis_barge_in_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_barge_in_tests PRIVATE diis_audio_core)
add_test(NAME diis_barge_in_tests COMMAND diis_barge_in_tests)

# Issue #77 (P6-V8): external-loopback tone-band metric and physical-silence
# hold detector (E3 model of the TEST-BRG-008 measurement instrument; the live
# E4 measurement itself runs on the target device through the harness).
add_executable(diis_loopback_monitor_tests tests/loopback_monitor_tests.cpp)
target_include_directories(diis_loopback_monitor_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_loopback_monitor_tests PRIVATE diis_audio_core)
add_test(NAME diis_loopback_monitor_tests COMMAND diis_loopback_monitor_tests)

# DEC-P6-010: raw s16le 48 kHz mono PCM playback source (TTS material) used by
# the barge-in harness; header-only and PipeWire-free so CI tests it directly.
add_executable(diis_barge_in_pcm_tests tests/barge_in_pcm_tests.cpp)
target_include_directories(diis_barge_in_pcm_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../tests
  ${CMAKE_CURRENT_SOURCE_DIR}/cli)
target_link_libraries(diis_barge_in_pcm_tests PRIVATE diis_audio_core)
add_test(NAME diis_barge_in_pcm_tests COMMAND diis_barge_in_pcm_tests)

# Issue #72 (P6-V3): WebRTC APM prefix validation + configure-time refusal tests.
# Registered unconditionally (artifact-free: throwaway fixtures only) so the
# default OFF build regress-guards every refusal branch with zero WebRTC deps.
include(${CMAKE_CURRENT_LIST_DIR}/aec_apm.cmake)
find_program(DIIS_PKG_CONFIG_EXECUTABLE pkg-config)
if(DIIS_PKG_CONFIG_EXECUTABLE)
  add_test(NAME diis_aec_apm_reject_tests
    COMMAND ${CMAKE_COMMAND}
      -DAEC_MODULE=${CMAKE_CURRENT_LIST_DIR}/aec_apm.cmake
      -DPROBE=${CMAKE_CURRENT_LIST_DIR}/tests/aec_apm_probe
      -DPKG_CONFIG_EXECUTABLE=${DIIS_PKG_CONFIG_EXECUTABLE}
      -DWORK=${CMAKE_CURRENT_BINARY_DIR}/aec-apm-reject-work
      -P ${CMAKE_CURRENT_LIST_DIR}/tests/aec_apm_reject_test.cmake)
endif()

# Issue #72 (P6-V3): route A — in-process WebRTC APM adapter (AEC3 + built-in
# VAD) implementing the frozen AECProvider. Default OFF keeps CI and other
# machines WebRTC-free; ON requires the pinned source-built persistent prefix
# (scripts/acceptance/webrtc-audio-processing-build.sh) and refuses configuration on a
# missing/bad prefix, version/SHA mismatch, missing license or bad pkg-config.
if(DIIS_BUILD_AEC)
  set(_diis_aec_prefix "${DIIS_WEBRTC_AUDIO_PROCESSING_PREFIX}")
  if(_diis_aec_prefix STREQUAL "")
    set(_diis_aec_prefix "$ENV{DIIS_WEBRTC_AUDIO_PROCESSING_PREFIX}")
  endif()
  if(_diis_aec_prefix STREQUAL "")
    if(DEFINED ENV{XDG_DATA_HOME} AND NOT "$ENV{XDG_DATA_HOME}" STREQUAL "")
      set(_diis_aec_prefix "$ENV{XDG_DATA_HOME}/diis/deps/webrtc-audio-processing/install")
    else()
      set(_diis_aec_prefix "$ENV{HOME}/.local/share/diis/deps/webrtc-audio-processing/install")
    endif()
  endif()
  diis_validate_webrtc_aec_prefix(PREFIX "${_diis_aec_prefix}"
                                  PKG_CONFIG "${DIIS_PKG_CONFIG_EXECUTABLE}")
  if(DEFINED ENV{PKG_CONFIG_PATH} AND NOT "$ENV{PKG_CONFIG_PATH}" STREQUAL "")
    set(ENV{PKG_CONFIG_PATH} "${DIIS_WEBRTC_APM_PC_DIR}:$ENV{PKG_CONFIG_PATH}")
  else()
    set(ENV{PKG_CONFIG_PATH} "${DIIS_WEBRTC_APM_PC_DIR}")
  endif()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(DIIS_WEBRTC_APM REQUIRED IMPORTED_TARGET libwebrtc-audio-processing-1)

  add_library(diis_aec_apm STATIC core/aec_engine_apm.cpp)
  target_include_directories(diis_aec_apm PUBLIC core)
  target_compile_features(diis_aec_apm PUBLIC cxx_std_20)
  target_link_libraries(diis_aec_apm PUBLIC diis_audio_core PkgConfig::DIIS_WEBRTC_APM)

  add_executable(diis_aec_apm_tests tests/aec_apm_tests.cpp)
  target_include_directories(diis_aec_apm_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
  target_link_libraries(diis_aec_apm_tests PRIVATE diis_aec_apm)
  # Issue #73 (P6-V4): POC measurement probe (route A APM + route B estimate
  # replay). Non-Test-ID evaluation tooling; outputs raw statistics JSON and
  # optional cleaned PCM for external ERLE analysis.
  add_executable(diis_aec_poc_probe cli/aec_poc_probe.cpp)
  target_link_libraries(diis_aec_poc_probe PRIVATE diis_aec_apm)
  set_target_properties(diis_aec_poc_probe PROPERTIES
    BUILD_RPATH "${DIIS_WEBRTC_APM_LIBDIR}"
    INSTALL_RPATH "${DIIS_WEBRTC_APM_LIBDIR}")
  # Pin the runtime search path to the persistent prefix so the test never
  # falls back to the system libwebrtc-audio-processing-1.so.3.
  set_target_properties(diis_aec_apm_tests PROPERTIES
    BUILD_RPATH "${DIIS_WEBRTC_APM_LIBDIR}"
    INSTALL_RPATH "${DIIS_WEBRTC_APM_LIBDIR}")
  add_test(NAME diis_aec_apm_tests COMMAND diis_aec_apm_tests)

  message(STATUS
    "DIIS_BUILD_AEC=ON: WebRTC APM ${DIIS_WEBRTC_APM_VERSION} from ${DIIS_WEBRTC_APM_PREFIX} "
    "(pkg-config libwebrtc-audio-processing-1; BSD-3-Clause; persistent prefix)")
endif()

if(DIIS_BUILD_PIPEWIRE_BACKEND)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)

  add_library(diis_pipewire_backend STATIC
    core/pipewire_device_backend.cpp
    core/pipewire_playback_sink.cpp
  )
  target_include_directories(diis_pipewire_backend PUBLIC core)
  target_compile_features(diis_pipewire_backend PUBLIC cxx_std_20)
  target_link_libraries(diis_pipewire_backend PUBLIC diis_audio_core PkgConfig::PIPEWIRE)

  add_executable(diis_pipewire_capture_cli cli/pipewire_capture_cli.cpp)
  target_link_libraries(diis_pipewire_capture_cli PRIVATE diis_pipewire_backend)

  # diis-tts-playback-harness (docs/20 §播放验收链路): stdin PCM chunks ->
  # service-exit upsampler -> 48k/2ch 10 ms frames -> waterline submitter ->
  # PlaybackController/FrameRing -> PipeWirePlaybackSink.  The upsampler TU is
  # compiled read-only from services/tts-ltvox (no link dependency on the
  # MODEL_SERVICES gate; the file has no other dependencies).
  add_executable(diis_tts_playback_harness
    cli/tts_playback_harness.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../services/tts-ltvox/resampler.cpp
  )
  target_include_directories(diis_tts_playback_harness PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/../services/tts-ltvox)
  target_link_libraries(diis_tts_playback_harness PRIVATE diis_pipewire_backend)

  # Issue #77 (P6-V8): barge-in end-to-end E4 harness (real sink/capture +
  # cutoff + StopReceipt control plane + external-loopback silence sampling).
  # AEC route A is compile-time optional: linked only when DIIS_BUILD_AEC=ON;
  # without it --aec apm refuses and --aec off reports honest UNAVAILABLE.
  add_executable(diis_barge_in_harness cli/barge_in_harness.cpp)
  target_link_libraries(diis_barge_in_harness PRIVATE diis_pipewire_backend diis_ipc)
  if(TARGET diis_aec_apm)
    target_link_libraries(diis_barge_in_harness PRIVATE diis_aec_apm)
    target_compile_definitions(diis_barge_in_harness PRIVATE DIIS_BARGE_IN_HAVE_APM=1)
  endif()

  message(STATUS "DIIS_BUILD_PIPEWIRE_BACKEND=ON: PipeWire backend + capture CLI + playback sink/harness enabled")
endif()
