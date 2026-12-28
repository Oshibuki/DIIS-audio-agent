cmake_minimum_required(VERSION 3.22)
project(diis_aec_apm_probe LANGUAGES CXX)

# Configure-time probe used by tests/aec_apm_reject_test.cmake: includes the
# production validation module and refuses configuration unless the prefix
# passes the same checks DIIS_BUILD_AEC=ON uses.
include("${AEC_APM_MODULE}")
diis_validate_webrtc_aec_prefix(PREFIX "${PREFIX}"
                                PKG_CONFIG "${PKG_CONFIG_EXECUTABLE}")
message(STATUS "PROBE_ACCEPTED")
