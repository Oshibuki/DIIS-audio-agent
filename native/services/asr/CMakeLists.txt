# diis-asr-service (P4): independent local ASR process.
# DIIS_BUILD_SHERPA_ASR stays OFF by default so CI and the sandbox have zero
# sherpa/ORT dependency; SherpaOnlineEngine lands with P4-V7 (#48) on the target.

add_library(diis_asr_core STATIC
  connection.cpp
  fake_engine.cpp
  resampler.cpp
  ring_layout.cpp
  service.cpp
  service_wire.cpp
  session.cpp
)
target_include_directories(diis_asr_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(diis_asr_core PUBLIC diis_ipc diis_audio_core)
target_compile_features(diis_asr_core PUBLIC cxx_std_20)

add_executable(diis-asr-service main.cpp)
target_link_libraries(diis-asr-service PRIVATE diis_asr_core)

add_executable(diis-asr-demo cli/asr_demo.cpp)
target_link_libraries(diis-asr-demo PRIVATE diis_asr_core)

add_executable(diis_asr_tests tests/asr_tests.cpp)
target_include_directories(diis_asr_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../tests)
target_link_libraries(diis_asr_tests PRIVATE diis_asr_core)
add_test(NAME diis_asr_tests COMMAND diis_asr_tests)

add_executable(diis-asr-harness cli/asr_harness.cpp)
target_link_libraries(diis-asr-harness PRIVATE diis_ipc diis_audio_core)

if(DIIS_BUILD_SHERPA_ASR)
  include(${CMAKE_CURRENT_SOURCE_DIR}/sherpa/SherpaOnnxPrebuilt.cmake)
  target_sources(diis_asr_core PRIVATE sherpa_engine.cpp)
  target_compile_definitions(diis_asr_core PUBLIC DIIS_ASR_HAS_SHERPA=1)
  foreach(_target diis_asr_core diis-asr-service diis-asr-demo diis_asr_tests)
    diis_link_sherpa_prebuilt(${_target})
  endforeach()
  # P4-V10 (#52): offline (non-streaming) second-candidate runner (Paraformer-zh).
  # Separate binary; does not touch the frozen streaming service contract.
  add_executable(diis-asr-offline cli/asr_offline.cpp)
  target_link_libraries(diis-asr-offline PRIVATE diis_ipc)
  diis_link_sherpa_prebuilt(diis-asr-offline)
endif()
