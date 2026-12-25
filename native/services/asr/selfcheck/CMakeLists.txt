# P4-V6 (#44): standalone sherpa-onnx build/inference self-check (target device only).
# This target is deliberately independent of diis-asr-service (#48): it proves RK-14
# (header/lib ABI match + a single coherent sherpa + ORT combo) before the real engine
# is wired into the ASR service.

# Fixed persistent directory holding the prebuilt sherpa C API and its bundled ORT.
# Never /tmp (tmpfs is wiped on reboot, P0 RK-14). Overridable for portability, but
# always without embedding a /home/<user> literal in this file.
set(DIIS_SHERPA_LIB_DIR "" CACHE PATH
    "Persistent directory with prebuilt libsherpa-onnx-c-api.so and bundled libonnxruntime.so")
if(NOT DIIS_SHERPA_LIB_DIR)
  set(_sherpa_pubcache "$ENV{HOME}/.pub-cache/hosted/pub.dev/sherpa_onnx_linux-1.13.8/linux/x64")
  if(EXISTS "${_sherpa_pubcache}/libsherpa-onnx-c-api.so"
     AND EXISTS "${_sherpa_pubcache}/libonnxruntime.so")
    set(DIIS_SHERPA_LIB_DIR "${_sherpa_pubcache}" CACHE PATH
        "Persistent directory with prebuilt sherpa C API and bundled ORT" FORCE)
  endif()
endif()

if(NOT DIIS_SHERPA_LIB_DIR)
  message(FATAL_ERROR
    "DIIS_SHERPA_LIB_DIR is not set and the default pub-cache 1.13.8 directory was not found. "
    "Point it at the persistent directory containing libsherpa-onnx-c-api.so and libonnxruntime.so.")
endif()

if(DIIS_SHERPA_LIB_DIR MATCHES "(^|/)tmp(/|$)")
  message(FATAL_ERROR "DIIS_SHERPA_LIB_DIR must not be under /tmp (volatile tmpfs, RK-14): ${DIIS_SHERPA_LIB_DIR}")
endif()

foreach(_required libsherpa-onnx-c-api.so libonnxruntime.so)
  if(NOT EXISTS "${DIIS_SHERPA_LIB_DIR}/${_required}")
    message(FATAL_ERROR "Missing ${_required} in DIIS_SHERPA_LIB_DIR=${DIIS_SHERPA_LIB_DIR}")
  endif()
endforeach()

add_executable(diis-sherpa-selfcheck sherpa_selfcheck.cpp)
target_include_directories(diis-sherpa-selfcheck PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../sherpa/include")
target_compile_features(diis-sherpa-selfcheck PRIVATE cxx_std_20)
target_link_libraries(diis-sherpa-selfcheck PRIVATE "${DIIS_SHERPA_LIB_DIR}/libsherpa-onnx-c-api.so")

# Pin the single sherpa + ORT combination to the fixed directory via DT_RPATH.
# --disable-new-dtags makes DT_RPATH take precedence over LD_LIBRARY_PATH so the
# process cannot accidentally mix in a second ORT (1.21/1.32) from the environment.
# libsherpa-onnx-c-api.so itself carries RPATH=$ORIGIN for its bundled libonnxruntime.so.
target_link_options(diis-sherpa-selfcheck PRIVATE "-Wl,--disable-new-dtags")
set_target_properties(diis-sherpa-selfcheck PROPERTIES
  BUILD_WITH_INSTALL_RPATH ON
  INSTALL_RPATH "${DIIS_SHERPA_LIB_DIR}"
  BUILD_RPATH "${DIIS_SHERPA_LIB_DIR}")
