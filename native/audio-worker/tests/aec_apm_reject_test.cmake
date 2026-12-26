# Rejection-test driver (ctest diis_aec_apm_reject_tests, issue #72).
# Mirrors the LTVOX_UPSTREAM_DIR rejection precedent: every refusal branch of
# diis_validate_webrtc_aec_prefix is exercised through a real configure of the
# probe project (tests/aec_apm_probe), plus a positive control so a function
# that rejects everything cannot pass. Fixtures are throwaway trees under WORK
# (the build tree) — never /tmp, never the real WebRTC prefix.
#
# Run via: cmake -DAEC_MODULE=... -DPROBE=... -DPKG_CONFIG_EXECUTABLE=... -DWORK=... -P aec_apm_reject_test.cmake

foreach(_req AEC_MODULE PROBE PKG_CONFIG_EXECUTABLE WORK)
  if(NOT DEFINED ${_req})
    message(FATAL_ERROR "reject test: -D${_req} is required")
  endif()
endforeach()

include("${AEC_MODULE}")

set(_cases 0)
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

macro(check_case)
  math(EXPR _cases "${_cases} + 1")
endmacro()

function(run_probe out_rc out_blob name prefix)
  set(build "${WORK}/build-${name}")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${PROBE}" -B "${build}"
            "-DAEC_APM_MODULE=${AEC_MODULE}"
            "-DPREFIX=${prefix}"
            "-DPKG_CONFIG_EXECUTABLE=${PKG_CONFIG_EXECUTABLE}"
    OUTPUT_VARIABLE o ERROR_VARIABLE e RESULT_VARIABLE rc)
  set(${out_rc} ${rc} PARENT_SCOPE)
  set(${out_blob} "${o}${e}" PARENT_SCOPE)
  file(REMOVE_RECURSE "${build}")
endfunction()

function(expect_refusal name rc blob needle)
  if(rc EQUAL 0)
    message(FATAL_ERROR "REJECT-TEST FAIL: '${name}' configured successfully, expected refusal")
  endif()
  if(NOT blob MATCHES "${needle}")
    message(FATAL_ERROR "REJECT-TEST FAIL: '${name}' refused without '${needle}':\n${blob}")
  endif()
  message(STATUS "REJECT-TEST OK: ${name} refused with '${needle}'")
endfunction()

# Build a prefix fixture with a valid-looking manifest/license/header/library/pc.
# Copyright..write_fixture(<root> <version> <source_sha> <pc_version>
#                           <license_text> <library_sha_override>)
function(write_fixture root version source_sha pc_version license_text library_sha_override)
  set(prefix "${root}/install")
  file(MAKE_DIRECTORY
    "${prefix}/include/webrtc-audio-processing-1/modules/audio_processing/include"
    "${prefix}/lib/x86_64-linux-gnu/pkgconfig"
    "${prefix}/share/diis/webrtc-audio-processing"
    "${prefix}/share/doc/webrtc-audio-processing")
  file(WRITE "${prefix}/include/webrtc-audio-processing-1/modules/audio_processing/include/audio_processing.h"
    "// fixture header\n")
  file(WRITE "${prefix}/lib/x86_64-linux-gnu/libwebrtc-audio-processing-1.so.3" "fixture-library")
  file(SHA256 "${prefix}/lib/x86_64-linux-gnu/libwebrtc-audio-processing-1.so.3" _actual_sha)
  if(library_sha_override STREQUAL "")
    set(_lib_sha "${_actual_sha}")
  else()
    set(_lib_sha "${library_sha_override}")
  endif()
  file(WRITE "${prefix}/share/doc/webrtc-audio-processing/COPYING" "${license_text}")
  string(CONFIGURE [=[
prefix=@prefix@
includedir=${prefix}/include
libdir=${prefix}/lib/x86_64-linux-gnu

Name: libwebrtc-audio-processing-1
Description: fixture
Version: @pc_version@
Libs: -L${libdir} -lwebrtc-audio-processing-1
Cflags: -I${includedir}/webrtc-audio-processing-1 -I${includedir}
]=] _pc_content @ONLY)
  set(pc_file "${prefix}/lib/x86_64-linux-gnu/pkgconfig/libwebrtc-audio-processing-1.pc")
  if(NOT pc_version STREQUAL "OMIT")
    file(WRITE "${pc_file}" "${_pc_content}")
  endif()
  string(CONFIGURE [=[
{
  "component": "libwebrtc-audio-processing",
  "version": "@version@",
  "source_sha256": "@source_sha@",
  "license": "BSD-3-Clause",
  "lib_dir": "lib/x86_64-linux-gnu",
  "library_relpath": "lib/x86_64-linux-gnu/libwebrtc-audio-processing-1.so.3",
  "library_sha256": "@_lib_sha@"
}
]=] _manifest @ONLY)
  file(WRITE "${prefix}/share/diis/webrtc-audio-processing/BUILD-INFO.json" "${_manifest}")
endfunction()

set(_good_license "Redistribution and use in source and binary forms, with or without\nmodification...\nNeither the name of Google nor the names of its contributors...\n")

# ---- case 1: missing prefix argument
run_probe(rc blob empty "")
expect_refusal(missing-prefix "${rc}" "${blob}" "requires DIIS_WEBRTC_AUDIO_PROCESSING_PREFIX")
check_case()

# ---- case 2: prefix under /tmp (never created)
run_probe(rc blob tmp "/tmp/diis-aec-prefix-not-allowed")
expect_refusal(tmp-prefix "${rc}" "${blob}" "under /tmp")
check_case()

# ---- case 3: nonexistent prefix
run_probe(rc blob missing "${WORK}/does-not-exist")
expect_refusal(missing-prefix-dir "${rc}" "${blob}" "does not exist")
check_case()

# ---- positive control: clean fixture accepted
write_fixture("${WORK}/good" "${DIIS_WEBRTC_APM_VERSION}"
  "${DIIS_WEBRTC_APM_SOURCE_SHA256}" "${DIIS_WEBRTC_APM_VERSION}"
  "${_good_license}" "")
run_probe(rc blob good "${WORK}/good/install")
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "REJECT-TEST FAIL: clean fixture was refused:\n${blob}")
endif()
if(NOT blob MATCHES "PROBE_ACCEPTED")
  message(FATAL_ERROR "REJECT-TEST FAIL: clean fixture did not reach PROBE_ACCEPTED:\n${blob}")
endif()
message(STATUS "REJECT-TEST OK: clean fixture configured")
check_case()

# ---- case 4: manifest missing
write_fixture("${WORK}/nomanifest" "${DIIS_WEBRTC_APM_VERSION}"
  "${DIIS_WEBRTC_APM_SOURCE_SHA256}" "${DIIS_WEBRTC_APM_VERSION}"
  "${_good_license}" "")
file(REMOVE "${WORK}/nomanifest/install/share/diis/webrtc-audio-processing/BUILD-INFO.json")
run_probe(rc blob nomanifest "${WORK}/nomanifest/install")
expect_refusal(no-manifest "${rc}" "${blob}" "manifest is missing")
check_case()

# ---- case 5: manifest version mismatch
write_fixture("${WORK}/badversion" "1.2"
  "${DIIS_WEBRTC_APM_SOURCE_SHA256}" "1.2" "${_good_license}" "")
run_probe(rc blob badversion "${WORK}/badversion/install")
expect_refusal(manifest-version "${rc}" "${blob}" "version mismatch")
check_case()

# ---- case 6: manifest source sha mismatch
write_fixture("${WORK}/badsource" "${DIIS_WEBRTC_APM_VERSION}"
  "0000000000000000000000000000000000000000000000000000000000000000"
  "${DIIS_WEBRTC_APM_VERSION}" "${_good_license}" "")
run_probe(rc blob badsource "${WORK}/badsource/install")
expect_refusal(source-sha "${rc}" "${blob}" "source SHA-256 mismatch")
check_case()

# ---- case 7: installed artifact sha mismatch
write_fixture("${WORK}/badart" "${DIIS_WEBRTC_APM_VERSION}"
  "${DIIS_WEBRTC_APM_SOURCE_SHA256}" "${DIIS_WEBRTC_APM_VERSION}"
  "${_good_license}" "1111111111111111111111111111111111111111111111111111111111111111")
run_probe(rc blob badart "${WORK}/badart/install")
expect_refusal(artifact-sha "${rc}" "${blob}" "artifact sha256 mismatch")
check_case()

# ---- case 8: license not BSD-3-Clause
write_fixture("${WORK}/badlicense" "${DIIS_WEBRTC_APM_VERSION}"
  "${DIIS_WEBRTC_APM_SOURCE_SHA256}" "${DIIS_WEBRTC_APM_VERSION}"
  "Some other license text\n" "")
run_probe(rc blob badlicense "${WORK}/badlicense/install")
expect_refusal(license-text "${rc}" "${blob}" "BSD-3-Clause")
check_case()

# ---- case 9: pkg-config file missing
write_fixture("${WORK}/nopc" "${DIIS_WEBRTC_APM_VERSION}"
  "${DIIS_WEBRTC_APM_SOURCE_SHA256}" "OMIT" "${_good_license}" "")
run_probe(rc blob nopc "${WORK}/nopc/install")
expect_refusal(pkg-config-file "${rc}" "${blob}" "pkg-config file missing")
check_case()

# ---- case 10: pkg-config reports a different version
write_fixture("${WORK}/badpc" "${DIIS_WEBRTC_APM_VERSION}"
  "${DIIS_WEBRTC_APM_SOURCE_SHA256}" "1.2" "${_good_license}" "")
run_probe(rc blob badpc "${WORK}/badpc/install")
expect_refusal(pkg-config-version "${rc}" "${blob}" "pkg-config version mismatch")
check_case()

message(STATUS "aec apm prefix validation tests: ${_cases} cases, 0 failed")
