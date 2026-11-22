add_executable(test_ui test_ui.c)
target_link_libraries(test_ui obh_ui_logic)
add_test(NAME ui_logic COMMAND test_ui)
