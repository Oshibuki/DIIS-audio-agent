# Minimal probe project for the ltvox upstream validation module.
# Configures successfully only when diis_validate_ltvox_upstream accepts the
# directory; every refusal is a FATAL_ERROR. Driven by
# selfcheck/ltvox-upstream-reject-test.cmake (ctest diis_tts_ltvox_reject_tests).
cmake_minimum_required(VERSION 3.22)
project(diis_ltvox_upstream_probe NONE)
include("${MODULE}")
diis_validate_ltvox_upstream(UPSTREAM_DIR "${UPSTREAM_DIR}" PIN "${PIN}" GIT "${PROBE_GIT}")
message(STATUS "ltvox upstream validation accepted ${UPSTREAM_DIR}")
