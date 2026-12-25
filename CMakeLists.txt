cmake_minimum_required(VERSION 3.25)
project(open_beach_head C)
set(CMAKE_C_STANDARD 11)
if(MSVC)   # clang-cl is the Windows release build; cl.exe itself is untested (ADR-0010)
  add_compile_options(/W3 /utf-8)
  if(CMAKE_C_COMPILER_ID STREQUAL "Clang")
    add_compile_options(/clang:-ffp-contract=off)   # clang folds a*b+c on constants as one fused step: last bit differs from the other builds
  endif()
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
  set(OBH_M "")
else()
  set(OBH_M m)   # libm; MSVC has it in the CRT
endif()
if(EMSCRIPTEN)   # web: always a fresh raylib for PLATFORM_Web / WebGL2 (ADR-0018), never the host's
  set(PLATFORM Web CACHE STRING "" FORCE)
  set(GRAPHICS GRAPHICS_API_OPENGL_ES3 CACHE STRING "" FORCE)
  set(OBH_DEV OFF CACHE BOOL "" FORCE)
else()
  find_package(raylib 5.0 QUIET)
endif()
if(NOT raylib_FOUND)
  include(FetchContent)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)  # raylib: skip its examples
  FetchContent_Declare(raylib GIT_REPOSITORY https://github.com/raysan5/raylib.git GIT_TAG 5.5 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(raylib)
  target_compile_definitions(raylib PRIVATE SUPPORT_FILEFORMAT_TGA=1)   # off by default in raylib's config.h; the game's UI art is .tga
endif()
option(OBH_DEV "Cheat menu and control channel (SPEC-DEBUG-001); release packages use OFF" ON)
if(OBH_DEV)
  add_compile_definitions(OBH_DEV=1)
endif()
add_subdirectory(src/audio)
add_library(obh_jsonl STATIC src/engine/jsonl.c)   # no raylib: testable alone
target_include_directories(obh_jsonl PUBLIC ${PROJECT_SOURCE_DIR}/src/engine)
target_link_libraries(obh_jsonl PUBLIC ${OBH_M})
target_compile_options(obh_jsonl PRIVATE $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wall -Wextra>)
add_library(obh_engine STATIC src/engine/gfx.c src/engine/view_fit.c src/engine/hud.c src/engine/input.c src/engine/sfx.c src/engine/events.c)
target_link_libraries(obh_engine PUBLIC obh_game)   # events.c reads game_ent_pos; the dev action table lives here too
if(OBH_DEV)
  target_sources(obh_engine PRIVATE src/engine/dev_overlay.c)
endif()
target_include_directories(obh_engine PUBLIC ${PROJECT_SOURCE_DIR}/include ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(obh_engine PUBLIC obh_jsonl obh_assets_rl obh_audio ${OBH_M})
target_compile_options(obh_engine PRIVATE $<$<NOT:$<C_COMPILER_ID:MSVC>>:-Wall -Wextra>)
add_executable(obh src/main.c)
if(OBH_DEV)
  target_sources(obh PRIVATE src/ctl.c)
endif()
add_subdirectory(src/ui)
target_link_libraries(obh obh_engine obh_ui raylib)
if(EXISTS ${PROJECT_SOURCE_DIR}/src/game/CMakeLists.txt)   # headless sim (work package G1)
  add_subdirectory(src/game)
  target_link_libraries(obh obh_game)
  target_compile_definitions(obh PRIVATE OBH_HAVE_GAME)
endif()

# asset loaders, tests, dev viewer (work package E)
enable_testing()
add_subdirectory(src/platform)
add_subdirectory(src/assets)
if(NOT EMSCRIPTEN)   # host tests and dev tools are desktop-only (SPEC-PLAT-026)
add_subdirectory(tests/assets)
add_subdirectory(tools/obh-view)

add_subdirectory(tests/engine)
add_subdirectory(tests/game)
add_subdirectory(tests/ui)
add_subdirectory(tests/audio)
add_subdirectory(tests/platform)
endif()
find_program(OBH_NODE node)
if(OBH_NODE AND NOT EMSCRIPTEN)   # tracked-asset guard (ADR-0017)
  add_test(NAME no_assets COMMAND ${OBH_NODE} ${PROJECT_SOURCE_DIR}/scripts/check-no-assets.mjs)
  add_test(NAME event_names COMMAND ${OBH_NODE} ${PROJECT_SOURCE_DIR}/scripts/check-event-names.mjs)   # docs/lessons.md L1
  add_test(NAME fidelity_card COMMAND ${OBH_NODE} ${PROJECT_SOURCE_DIR}/scripts/fidelity-score.mjs --check)   # SPEC-FID-004
  add_test(NAME lessons COMMAND ${OBH_NODE} ${PROJECT_SOURCE_DIR}/scripts/check-lessons.mjs)   # duplicate lesson IDs
endif()

if(EMSCRIPTEN)   # page shell + runtime flags (ADR-0018); assets are packed by scripts/build.mjs, not by emcc
  set_target_properties(obh PROPERTIES SUFFIX ".html")
  target_link_options(obh PRIVATE --shell-file ${PROJECT_SOURCE_DIR}/web/shell.html
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=256MB -sMAXIMUM_MEMORY=1GB -sSTACK_SIZE=1MB
    -sEXPORTED_RUNTIME_METHODS=FS,ENV,callMain,HEAPF32 -lidbfs.js -sFORCE_FILESYSTEM=1 -sINVOKE_RUN=0 -sMODULARIZE=0 -sEXIT_RUNTIME=0)
endif()
