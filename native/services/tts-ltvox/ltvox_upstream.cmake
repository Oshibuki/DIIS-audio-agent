# DIIS-owned LtVox upstream validation (docs/20 §上游 pin 与路径强校验).
# Included by services/tts-ltvox/CMakeLists.txt; the same function is driven
# directly by the rejection tests under selfcheck/ (ctest
# diis_tts_ltvox_reject_tests), so every refusal branch stays covered.
#
# The upstream checkout is strictly read-only: git is invoked with
# GIT_OPTIONAL_LOCKS=0 so even `status` cannot refresh .git/index, and no
# build output ever lands inside the upstream tree.

set(DIIS_LTVOX_UPSTREAM_PIN "811d669b07eebcf96c9ad2b72fa022823eeef1c5"
    CACHE STRING "Exact git commit the LtVox upstream checkout must sit on (Apache-2.0)")

# diis_validate_ltvox_upstream(UPSTREAM_DIR <path> [PIN <sha>] [GIT <exe>])
# FATAL_ERRORs with an actionable message on any violation:
#   1. no .git            -> tarball snapshot, refused
#   2. HEAD != pin        -> unvalidated revision, refused
#   3. main/engine dirty  -> tampered engine sources, refused
# plus the blob-layout presence checks (models/u16, models/speech16.lex) that
# prove the directory really is an ltvox-esp32c3 checkout.
function(diis_validate_ltvox_upstream)
  cmake_parse_arguments(VU "" "UPSTREAM_DIR;PIN;GIT" "" ${ARGN})
  if(NOT VU_PIN)
    set(VU_PIN "${DIIS_LTVOX_UPSTREAM_PIN}")
  endif()
  if(VU_UPSTREAM_DIR STREQUAL "")
    message(FATAL_ERROR
      "DIIS_BUILD_LTVOX_TTS=ON requires LTVOX_UPSTREAM_DIR pointing at the "
      "pinned ltvox-esp32c3 checkout (git commit ${VU_PIN}). Pass "
      "-DLTVOX_UPSTREAM_DIR=<path> or export LTVOX_UPSTREAM_DIR. An unvalidated "
      "or vendored upstream copy must never reach the binary (docs/20 "
      "§上游 pin 与路径强校验).")
  endif()
  if(NOT IS_DIRECTORY "${VU_UPSTREAM_DIR}/models/u16"
     OR NOT EXISTS "${VU_UPSTREAM_DIR}/models/speech16.lex")
    message(FATAL_ERROR
      "LTVOX_UPSTREAM_DIR='${VU_UPSTREAM_DIR}' is not an ltvox-esp32c3 "
      "checkout: models/u16/ or models/speech16.lex is missing.")
  endif()
  if(NOT IS_DIRECTORY "${VU_UPSTREAM_DIR}/.git")
    message(FATAL_ERROR
      "LTVOX_UPSTREAM_DIR='${VU_UPSTREAM_DIR}' has no .git; tarball "
      "snapshots are refused - the pin must be a real git checkout.")
  endif()
  set(_git "${VU_GIT}")
  if(_git STREQUAL "")
    # A plain variable named _git would mask the cache entry find_program
    # writes, so take the result through a distinct variable.
    find_program(_diis_ltvox_git git)
    set(_git "${_diis_ltvox_git}")
  endif()
  if(NOT _git)
    message(FATAL_ERROR "LTVOX_UPSTREAM_DIR pin check requires git; not found on PATH.")
  endif()
  # Never let git write optional locks into the upstream .git (read-only), and
  # never inherit a parent checkout's GIT_* overrides (git hooks export
  # GIT_DIR/GIT_INDEX_FILE; they would retarget these probes at another repo).
  set(_saved_locks "$ENV{GIT_OPTIONAL_LOCKS}")
  set(ENV{GIT_OPTIONAL_LOCKS} "0")
  foreach(_v GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR GIT_PREFIX)
    set(ENV${_v} "$ENV{${_v}}")
    unset(ENV{${_v}})  # set(... "") would export an empty value; git rejects that
  endforeach()
  execute_process(
    COMMAND "${_git}" rev-parse HEAD
    WORKING_DIRECTORY "${VU_UPSTREAM_DIR}"
    OUTPUT_VARIABLE _head OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE _rc)
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "git rev-parse HEAD failed in LTVOX_UPSTREAM_DIR='${VU_UPSTREAM_DIR}'.")
  endif()
  if(NOT _head STREQUAL VU_PIN)
    message(FATAL_ERROR
      "LTVOX_UPSTREAM_DIR HEAD is '${_head}' but must equal pin "
      "'${VU_PIN}' (docs/20 §上游 pin 与路径强校验).")
  endif()
  execute_process(
    COMMAND "${_git}" status --porcelain -- main/engine/
    WORKING_DIRECTORY "${VU_UPSTREAM_DIR}"
    OUTPUT_VARIABLE _dirty OUTPUT_STRIP_TRAILING_WHITESPACE)
  set(ENV{GIT_OPTIONAL_LOCKS} "${_saved_locks}")
  foreach(_v GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR GIT_PREFIX)
    if(NOT "x${ENV${_v}}" STREQUAL "x")
      set(ENV{${_v}} "${ENV${_v}}")
    endif()
  endforeach()
  if(NOT _dirty STREQUAL "")
    message(FATAL_ERROR
      "LTVOX_UPSTREAM_DIR='${VU_UPSTREAM_DIR}' has uncommitted changes "
      "under main/engine/; the pinned checkout must be clean.")
  endif()
  set(DIIS_LTVOX_UPSTREAM_HEAD "${_head}" PARENT_SCOPE)
endfunction()
