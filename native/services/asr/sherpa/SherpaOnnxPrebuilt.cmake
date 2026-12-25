# Locate the fixed persistent prebuilt sherpa-onnx 1.13.8 C API and its bundled ORT,
# and pin a target to them via DT_RPATH (never /tmp, never LD_LIBRARY_PATH).
# Shared by selfcheck/ (#44) and the main ASR service (#48) so both link identically.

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

# CMAKE_CURRENT_FUNCTION_LIST_DIR is .../native/services/asr/sherpa.
function(diis_link_sherpa_prebuilt target)
  target_include_directories(${target} PRIVATE
      "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/include")
  target_link_libraries(${target} PRIVATE
      "${DIIS_SHERPA_LIB_DIR}/libsherpa-onnx-c-api.so")
  target_link_options(${target} PRIVATE "-Wl,--disable-new-dtags")
  set_target_properties(${target} PROPERTIES
      BUILD_WITH_INSTALL_RPATH ON
      INSTALL_RPATH "${DIIS_SHERPA_LIB_DIR}"
      BUILD_RPATH "${DIIS_SHERPA_LIB_DIR}")
endfunction()
