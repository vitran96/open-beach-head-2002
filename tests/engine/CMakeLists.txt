add_executable(test_jsonl test_jsonl.c)
target_link_libraries(test_jsonl obh_jsonl)
target_include_directories(test_jsonl PRIVATE ${PROJECT_SOURCE_DIR}/src)
add_test(NAME jsonl COMMAND test_jsonl)
