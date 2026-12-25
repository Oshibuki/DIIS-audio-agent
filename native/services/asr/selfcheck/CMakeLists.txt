# P4-V6 (#44): standalone sherpa-onnx build/inference self-check (target device only).
# Independent of diis-asr-service (#48); shares the fixed-directory DT_RPATH link
# rules via sherpa/SherpaOnnxPrebuilt.cmake.

include(${CMAKE_CURRENT_SOURCE_DIR}/../sherpa/SherpaOnnxPrebuilt.cmake)

add_executable(diis-sherpa-selfcheck sherpa_selfcheck.cpp)
target_compile_features(diis-sherpa-selfcheck PRIVATE cxx_std_20)
diis_link_sherpa_prebuilt(diis-sherpa-selfcheck)
