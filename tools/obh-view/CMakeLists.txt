add_executable(obh-view main.c)
target_link_libraries(obh-view obh_assets_rl ${OBH_M})
# Smoke test: opens every real asset; exits 77 (skipped) when no asset dir exists.
add_test(NAME assets_smoke COMMAND obh-view --check)
set_tests_properties(assets_smoke PROPERTIES SKIP_RETURN_CODE 77 WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
