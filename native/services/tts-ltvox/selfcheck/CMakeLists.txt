# Target-device LtVox self-check (issue #60, mirrors the P4-V6 sherpa
# selfcheck pattern): a standalone binary that exercises the upstream ABI,
# blob magic/loader validation and real three-voice synthesis WITHOUT pulling
# in diis-tts-ltvox-service or the frozen IPC/data-plane stack. Manual runs
# only — deliberately no add_test (docs/15: E4 evidence comes from operator
# runs, not CI). Requires DIIS_BUILD_LTVOX_TTS=ON (validated upstream pin).

add_executable(diis-ltvox-selfcheck ltvox_selfcheck.cpp)
target_link_libraries(diis-ltvox-selfcheck PRIVATE diis_ltvox_bridge Threads::Threads)
target_compile_features(diis-ltvox-selfcheck PRIVATE cxx_std_20)
