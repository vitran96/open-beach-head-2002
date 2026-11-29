add_executable(test_audio test_audio.c)
target_link_libraries(test_audio obh_audio_logic raylib)
add_test(NAME audio_logic COMMAND test_audio)
