add_library(obh_game STATIC game.c ai.c)
target_include_directories(obh_game PUBLIC ${PROJECT_SOURCE_DIR}/include PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(obh_game PUBLIC obh_assets ${OBH_M})
target_compile_options(obh_game PRIVATE $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wall -Wextra>)
