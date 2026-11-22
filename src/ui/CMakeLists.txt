# Front-end: pure logic (testable headless) + raylib drawing/audio.
add_library(obh_ui_logic STATIC ui_data.c ui_flow.c)
target_include_directories(obh_ui_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(obh_ui_logic PRIVATE $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wall -Wextra>)
add_library(obh_ui STATIC ui.c ui_vehicle.c)
target_link_libraries(obh_ui PUBLIC ${OBH_M} obh_ui_logic obh_engine obh_audio obh_platform raylib)
target_compile_options(obh_ui PRIVATE $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wall -Wextra -Wno-missing-field-initializers>)
