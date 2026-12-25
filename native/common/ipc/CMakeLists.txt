add_library(diis_ipc STATIC
  framing.cpp
  json_lite.cpp
  handshake.cpp
  uds.cpp
  fd_pass.cpp
)
target_include_directories(diis_ipc PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(diis_ipc PUBLIC cxx_std_20)

add_executable(diis_ipc_tests tests/ipc_tests.cpp)
target_include_directories(diis_ipc_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../tests)
target_link_libraries(diis_ipc_tests PRIVATE diis_ipc)
add_test(NAME diis_ipc_tests COMMAND diis_ipc_tests)

add_executable(diis_test_control_server tests/test_control_server.cpp)
target_link_libraries(diis_test_control_server PRIVATE diis_ipc)
