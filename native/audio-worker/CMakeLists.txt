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
  core/playback_drain_gate.cpp
  core/playback_control.cpp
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

  message(STATUS "DIIS_BUILD_PIPEWIRE_BACKEND=ON: PipeWire backend + capture CLI + playback sink/harness enabled")
endif()
