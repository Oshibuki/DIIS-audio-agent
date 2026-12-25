add_library(diis_audio_core STATIC
  core/frame_ring.cpp
  core/fake_device_backend.cpp
  core/capture_pipeline.cpp
)
target_include_directories(diis_audio_core PUBLIC core)
target_compile_features(diis_audio_core PUBLIC cxx_std_20)

add_executable(diis_audio_core_tests tests/core_tests.cpp)
target_include_directories(diis_audio_core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests)
target_link_libraries(diis_audio_core_tests PRIVATE diis_audio_core)
add_test(NAME diis_audio_core_tests COMMAND diis_audio_core_tests)

if(DIIS_BUILD_PIPEWIRE_BACKEND)
  message(STATUS "DIIS_BUILD_PIPEWIRE_BACKEND=ON: PipeWire backend sources arrive in T8a")
endif()
