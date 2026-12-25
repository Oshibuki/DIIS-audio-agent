# diis-asr-service (P4): independent local ASR process.
# DIIS_BUILD_SHERPA_ASR stays OFF by default so CI and the sandbox have zero
# sherpa/ORT dependency; the real engine lands with P4-V6 (#44) on the target.

if(DIIS_BUILD_SHERPA_ASR)
  message(FATAL_ERROR
    "DIIS_BUILD_SHERPA_ASR=ON is not available in P4-V1 (#45); "
    "SherpaOnlineEngine is implemented by P4-V6 (#44) on the target device.")
endif()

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
