# Shared audio frame ring (ADR-019): usable by any local process without
# pulling in device/playback semantics.
add_library(diis_frame_ring STATIC
  frame_ring.cpp
)
target_include_directories(diis_frame_ring PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(diis_frame_ring PUBLIC cxx_std_20)

# Links ONLY diis_frame_ring on purpose: guards the standalone-linkage promise.
add_executable(diis_frame_ring_tests tests/frame_ring_standalone.cpp)
target_include_directories(diis_frame_ring_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../tests)
target_link_libraries(diis_frame_ring_tests PRIVATE diis_frame_ring)
add_test(NAME diis_frame_ring_tests COMMAND diis_frame_ring_tests)
