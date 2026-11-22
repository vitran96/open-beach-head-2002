# test_assets uses mkdtemp/unistd (POSIX only); path lookup is covered on Windows by tests/platform.
if(NOT WIN32)
  add_executable(test_assets test_assets.c)
  target_link_libraries(test_assets obh_assets_rl)
  add_test(NAME assets_unit COMMAND test_assets)
endif()
