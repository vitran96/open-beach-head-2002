# Cross-compile for Windows x86_64 from Linux/macOS with MinGW-w64.
# cmake -S . -B out/build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64-x86_64.cmake
# raylib is fetched (FetchContent) because the host raylib is not a Windows build.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(_tp x86_64-w64-mingw32)
set(CMAKE_C_COMPILER ${_tp}-gcc)
set(CMAKE_RC_COMPILER ${_tp}-windres)
# set even when absent (nix): the ONLY modes then hide the host's Linux raylib, so it is fetched
set(CMAKE_FIND_ROOT_PATH /usr/${_tp})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
# Ship a self-contained exe (no libgcc/winpthread DLLs next to it).
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static -static-libgcc")
# Run ctest through Wine when it is on PATH (nix dev shell provides it).
find_program(OBH_WINE NAMES wine64 wine)
if(OBH_WINE)
  set(CMAKE_CROSSCOMPILING_EMULATOR ${OBH_WINE})
endif()
