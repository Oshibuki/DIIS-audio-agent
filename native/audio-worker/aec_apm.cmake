# DIIS-owned validation for the source-built WebRTC APM prefix (P6-V3, issue #72).
#
# Included by audio-worker/CMakeLists.txt. The same function is driven directly
# by the rejection tests under tests/ (ctest diis_aec_apm_reject_tests), so
# every refusal branch stays covered without needing WebRTC artifacts.
#
# DIIS_BUILD_AEC is OFF by default: CI and other machines never touch this
# module beyond registering the artifact-free rejection test. With ON the
# install prefix must be the persistent prefix produced by
# scripts/acceptance/webrtc-audio-processing-build.sh (no /tmp, pinned version + source
# SHA-256, BSD-3-Clause license present, artifact SHA-256 intact, and
# pkg-config libwebrtc-audio-processing-1 resolving the same version).

set(DIIS_WEBRTC_APM_VERSION "1.3"
    CACHE STRING "Pinned libwebrtc-audio-processing version (source build)")
set(DIIS_WEBRTC_APM_SOURCE_SHA256
    "b04404884e705464c1a2da0d5036ae0fc02d87ed150faa7da4536c99d6966660"
    CACHE STRING "Pinned libwebrtc-audio-processing v1.3 source tarball SHA-256")

# diis_validate_webrtc_aec_prefix(PREFIX <dir> [PKG_CONFIG <exe>]
#                                 [VERSION <str>] [SOURCE_SHA256 <str>])
# FATAL_ERRORs with an actionable message on any violation and exports
# DIIS_WEBRTC_APM_PREFIX / DIIS_WEBRTC_APM_LIBDIR / DIIS_WEBRTC_APM_PC_DIR.
function(diis_validate_webrtc_aec_prefix)
  cmake_parse_arguments(V "" "PREFIX;PKG_CONFIG;VERSION;SOURCE_SHA256" "" ${ARGN})
  if(NOT DEFINED V_VERSION OR V_VERSION STREQUAL "")
    set(V_VERSION "${DIIS_WEBRTC_APM_VERSION}")
  endif()
  if(NOT DEFINED V_SOURCE_SHA256 OR V_SOURCE_SHA256 STREQUAL "")
    set(V_SOURCE_SHA256 "${DIIS_WEBRTC_APM_SOURCE_SHA256}")
  endif()
  if(NOT DEFINED V_PREFIX OR V_PREFIX STREQUAL "")
    message(FATAL_ERROR
      "DIIS_BUILD_AEC=ON requires DIIS_WEBRTC_AUDIO_PROCESSING_PREFIX pointing "
      "at the persistent install prefix (default "
      "\${XDG_DATA_HOME:-$HOME/.local/share}/diis/deps/webrtc-audio-processing/install). "
      "Build it with scripts/acceptance/webrtc-audio-processing-build.sh "
      "(docs/22 §资源、构建与配置).")
  endif()

  get_filename_component(_abs "${V_PREFIX}" ABSOLUTE)
  get_filename_component(_real "${V_PREFIX}" REALPATH)
  foreach(_cand "${_abs}" "${_real}")
    if(_cand MATCHES "^/(tmp|var/tmp)(/|$)")
      message(FATAL_ERROR
        "DIIS_WEBRTC_AUDIO_PROCESSING_PREFIX='${V_PREFIX}' resolves under /tmp "
        "or /var/tmp; use the persistent prefix "
        "\${XDG_DATA_HOME:-$HOME/.local/share}/diis/deps/webrtc-audio-processing/ "
        "(docs/22 §资源、构建与配置).")
    endif()
  endforeach()
  if(NOT IS_DIRECTORY "${_real}")
    message(FATAL_ERROR
      "DIIS_WEBRTC_AUDIO_PROCESSING_PREFIX='${V_PREFIX}' does not exist; run "
      "scripts/acceptance/webrtc-audio-processing-build.sh to build and install WebRTC "
      "APM into the persistent prefix.")
  endif()

  set(_prefix "${_real}")
  set(_manifest
      "${_prefix}/share/diis/webrtc-audio-processing/BUILD-INFO.json")
  if(NOT EXISTS "${_manifest}")
    message(FATAL_ERROR
      "AEC prefix install manifest is missing at '${_manifest}'; the prefix is "
      "missing WebRTC artifacts or was not produced by "
      "scripts/acceptance/webrtc-audio-processing-build.sh (refusing configuration, "
      "never falling back).")
  endif()
  file(READ "${_manifest}" _json)
  string(JSON _component ERROR_VARIABLE _jerr GET "${_json}" "component")
  if(_jerr OR NOT _component STREQUAL "libwebrtc-audio-processing")
    message(FATAL_ERROR
      "AEC prefix manifest '${_manifest}' is malformed or for another "
      "component (${_component}).")
  endif()
  string(JSON _version ERROR_VARIABLE _jerr GET "${_json}" "version")
  if(_jerr OR NOT _version STREQUAL V_VERSION)
    message(FATAL_ERROR
      "AEC prefix WebRTC version mismatch: manifest has '${_version}', "
      "expected pinned '${V_VERSION}'.")
  endif()
  string(JSON _source_sha ERROR_VARIABLE _jerr GET "${_json}" "source_sha256")
  if(_jerr OR NOT _source_sha STREQUAL V_SOURCE_SHA256)
    message(FATAL_ERROR
      "AEC prefix source SHA-256 mismatch: manifest has '${_source_sha}', "
      "expected pinned '${V_SOURCE_SHA256}' (unvalidated upstream source).")
  endif()
  string(JSON _license ERROR_VARIABLE _jerr GET "${_json}" "license")
  if(_jerr OR NOT _license STREQUAL "BSD-3-Clause")
    message(FATAL_ERROR
      "AEC prefix license registration mismatch: expected BSD-3-Clause, got "
      "'${_license}'.")
  endif()
  string(JSON _lib_rel ERROR_VARIABLE _jerr GET "${_json}" "library_relpath")
  string(JSON _lib_sha ERROR_VARIABLE _jerr GET "${_json}" "library_sha256")
  string(JSON _lib_dir ERROR_VARIABLE _jerr GET "${_json}" "lib_dir")
  if(_jerr OR _lib_rel STREQUAL "" OR _lib_sha STREQUAL "" OR _lib_dir STREQUAL "")
    message(FATAL_ERROR
      "AEC prefix manifest '${_manifest}' is missing library_relpath / "
      "library_sha256 / lib_dir.")
  endif()

  set(_lib_file "${_prefix}/${_lib_rel}")
  if(NOT EXISTS "${_lib_file}")
    message(FATAL_ERROR
      "AEC prefix install is incomplete: library missing at '${_lib_file}'.")
  endif()
  file(SHA256 "${_lib_file}" _actual_sha)
  if(NOT _actual_sha STREQUAL _lib_sha)
    message(FATAL_ERROR
      "AEC prefix artifact sha256 mismatch for '${_lib_file}': manifest "
      "'${_lib_sha}', actual '${_actual_sha}' (partial or tampered install; "
      "re-run scripts/acceptance/webrtc-audio-processing-build.sh).")
  endif()

  set(_header
      "${_prefix}/include/webrtc-audio-processing-1/modules/audio_processing/include/audio_processing.h")
  if(NOT EXISTS "${_header}")
    message(FATAL_ERROR
      "AEC prefix install is incomplete: WebRTC header missing at '${_header}'.")
  endif()
  set(_pc "${_prefix}/${_lib_dir}/pkgconfig/libwebrtc-audio-processing-1.pc")
  if(NOT EXISTS "${_pc}")
    message(FATAL_ERROR
      "AEC prefix install is incomplete: pkg-config file missing at '${_pc}'.")
  endif()

  set(_copying "${_prefix}/share/doc/webrtc-audio-processing/COPYING")
  if(NOT EXISTS "${_copying}")
    message(FATAL_ERROR
      "AEC prefix license file is missing at '${_copying}' (BSD-3-Clause "
      "registration is required before building against WebRTC APM).")
  endif()
  file(READ "${_copying}" _license_text)
  if(NOT _license_text MATCHES "Redistribution and use in source and binary forms"
     OR NOT _license_text MATCHES "Neither the name of Google")
    message(FATAL_ERROR
      "AEC prefix license file '${_copying}' is not the expected BSD-3-Clause "
      "text.")
  endif()

  if(NOT V_PKG_CONFIG STREQUAL "")
    if(DEFINED ENV{PKG_CONFIG_PATH} AND NOT "$ENV{PKG_CONFIG_PATH}" STREQUAL "")
      set(_pc_path "${_prefix}/${_lib_dir}/pkgconfig:$ENV{PKG_CONFIG_PATH}")
    else()
      set(_pc_path "${_prefix}/${_lib_dir}/pkgconfig")
    endif()
    execute_process(
      COMMAND "${CMAKE_COMMAND}" -E env "PKG_CONFIG_PATH=${_pc_path}"
              "${V_PKG_CONFIG}" --modversion libwebrtc-audio-processing-1
      OUTPUT_VARIABLE _pc_version
      ERROR_VARIABLE _pc_error
      OUTPUT_STRIP_TRAILING_WHITESPACE
      RESULT_VARIABLE _pc_rc)
    if(NOT _pc_rc EQUAL 0)
      message(FATAL_ERROR
        "AEC prefix pkg-config cannot resolve libwebrtc-audio-processing-1 "
        "from '${_prefix}/${_lib_dir}/pkgconfig' (${_pc_error}); refusing "
        "configuration.")
    endif()
    if(NOT _pc_version STREQUAL V_VERSION)
      message(FATAL_ERROR
        "AEC prefix pkg-config version mismatch: libwebrtc-audio-processing-1 "
        "reports '${_pc_version}', expected pinned '${V_VERSION}'.")
    endif()
  endif()

  set(DIIS_WEBRTC_APM_PREFIX "${_prefix}" PARENT_SCOPE)
  set(DIIS_WEBRTC_APM_LIBDIR "${_prefix}/${_lib_dir}" PARENT_SCOPE)
  set(DIIS_WEBRTC_APM_PC_DIR "${_prefix}/${_lib_dir}/pkgconfig" PARENT_SCOPE)
endfunction()
