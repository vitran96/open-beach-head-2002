# Audio: pure helpers (headless-testable) + raylib playback.
add_library(obh_audio_logic STATIC audio_logic.c)
target_include_directories(obh_audio_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(obh_audio_logic PUBLIC ${OBH_M})
target_compile_options(obh_audio_logic PRIVATE $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wall -Wextra>)
add_library(obh_audio STATIC audio.c)
target_include_directories(obh_audio PUBLIC ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(obh_audio PUBLIC obh_audio_logic obh_assets_rl raylib ${OBH_M})
target_compile_options(obh_audio PRIVATE $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wall -Wextra>)
