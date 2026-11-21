add_executable(test_game test_game.c)
target_link_libraries(test_game obh_game)
add_test(NAME game_sim COMMAND test_game)
set_tests_properties(game_sim PROPERTIES WORKING_DIRECTORY ${PROJECT_SOURCE_DIR})
