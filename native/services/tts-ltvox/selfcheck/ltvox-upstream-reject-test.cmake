# Rejection-test driver (ctest diis_tts_ltvox_reject_tests, issue #60).
# Proves each LTVOX_UPSTREAM_DIR strong check refuses configuration:
#   1. HEAD not exactly on the pin
#   2. main/engine/ dirty in the pinned checkout
#   3. no .git (tarball snapshot)
# plus a positive control (clean pinned fixture must be accepted) so a
# function that rejects everything cannot pass. Fixtures are throwaway git
# repos built with `git init`; the real upstream directory is never involved.
#
# Run via: cmake -DMODULE=... -DPROJECT=... -DGIT_EXECUTABLE=... -DWORK=... -P selfcheck/ltvox-upstream-reject-test.cmake

foreach(_req MODULE PROJECT GIT_EXECUTABLE WORK)
  if(NOT DEFINED ${_req})
    message(FATAL_ERROR "reject test: -D${_req} is required")
  endif()
endforeach()

set(_cases 0)
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

macro(check_case)
  math(EXPR _cases "${_cases} + 1")
endmacro()

function(git_fixture name)
  set(dir "${WORK}/${name}")
  file(MAKE_DIRECTORY "${dir}/main/engine" "${dir}/models/u16")
  file(WRITE "${dir}/main/engine/stream8.cpp" "// fixture\n")
  file(WRITE "${dir}/models/u16/acoustic.shared" "LV16U002fixture")
  file(WRITE "${dir}/models/speech16.lex" "CH8LEX01fixture")
  # Isolate from the developer's git identity, system config and any ambient
  # GIT_* overrides (ctest runs inside git hooks export GIT_DIR/GIT_INDEX_FILE,
  # which would retarget these fixture commands at the DIIS repository!).
  set(_saved_home "$ENV{HOME}")
  set(_saved_cfg "$ENV{GIT_CONFIG_NOSYSTEM}")
  set(ENV{HOME} "${WORK}")
  set(ENV{GIT_CONFIG_NOSYSTEM} "1")
  # Cleared for the whole script run on purpose (never restored): every later
  # git/CMake invocation in this driver must also target the fixtures only.
  foreach(_v GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR GIT_PREFIX)
    unset(ENV{${_v}})  # set(... "") would export an empty value; git rejects that
  endforeach()
  execute_process(COMMAND "${GIT_EXECUTABLE}" init -q "${dir}" RESULT_VARIABLE rc)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "fixture git init failed (${rc})")
  endif()
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" -C "${dir}" -c user.email=diis@localhost -c user.name=diis-test
            -c commit.gpgsign=false add -A
    RESULT_VARIABLE rc)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "fixture git add failed (${rc})")
  endif()
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" -C "${dir}" -c user.email=diis@localhost -c user.name=diis-test
            -c commit.gpgsign=false commit -q -m fixture
    RESULT_VARIABLE rc OUTPUT_VARIABLE out)
  set(ENV{HOME} "${_saved_home}")
  set(ENV{GIT_CONFIG_NOSYSTEM} "${_saved_cfg}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "fixture git commit failed (${rc}): ${out}")
  endif()
endfunction()

# configure the probe project against a fixture; rc != 0 means refusal
function(run_probe out_rc out_blob name upstream pin)
  set(build "${WORK}/build-${name}")
  # Child cmake must not see an ambient GIT_DIR either (module runs git).
  foreach(_v GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR GIT_PREFIX)
    unset(ENV{${_v}})
  endforeach()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${PROJECT}" -B "${build}" -DMODULE=${MODULE}
            "-DUPSTREAM_DIR=${upstream}" "-DPIN=${pin}" "-DPROBE_GIT=${GIT_EXECUTABLE}"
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

# ---- case 1: no .git (tarball snapshot)
set(tarball "${WORK}/snapshot")
file(MAKE_DIRECTORY "${tarball}/main/engine" "${tarball}/models/u16")
file(WRITE "${tarball}/models/u16/acoustic.shared" "x")
file(WRITE "${tarball}/models/speech16.lex" "x")
run_probe(rc blob nogit "${tarball}" deadbeef)
expect_refusal(no-git "${rc}" "${blob}" "has no .git")
check_case()

# ---- shared pinned fixture (one commit; HEAD is whatever git produced)
git_fixture(base)
execute_process(
  COMMAND "${GIT_EXECUTABLE}" -C "${WORK}/base" rev-parse HEAD
  OUTPUT_VARIABLE base_head OUTPUT_STRIP_TRAILING_WHITESPACE)

# ---- case 2: HEAD not on the pin
run_probe(rc blob head "${WORK}/base" 0000000000000000000000000000000000000000)
expect_refusal(head-mismatch "${rc}" "${blob}" "must equal pin")
check_case()

# ---- positive control: exact pin, clean tree
run_probe(rc blob clean "${WORK}/base" ${base_head})
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "REJECT-TEST FAIL: clean pinned fixture was refused:\n${blob}")
endif()
message(STATUS "REJECT-TEST OK: clean pinned fixture configured")
check_case()

# ---- case 3: pinned HEAD but main/engine/ dirty
file(WRITE "${WORK}/base/main/engine/stream8.cpp" "// tampered\n")
run_probe(rc blob dirty "${WORK}/base" ${base_head})
expect_refusal(engine-dirty "${rc}" "${blob}" "uncommitted changes")
check_case()

message(STATUS "ltvox upstream validation tests: ${_cases} cases, 0 failed")
