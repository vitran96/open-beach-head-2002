# MSVC-ABI cross build from Linux: clang-cl + lld-link against the xwin-splatted CRT/SDK.
# One-time (downloads Microsoft's CRT/SDK, accepts their licence; never commit the result):
#   nix develop --offline -c xwin --accept-license --cache-dir out/xwin-cache splat --output out/xwin
# Use:  cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/msvc-clang-cl.cmake -DXWIN_DIR=$PWD/out/xwin ...
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
if(NOT XWIN_DIR)
  set(XWIN_DIR "${CMAKE_CURRENT_LIST_DIR}/../../out/xwin")
endif()
cmake_path(NORMAL_PATH XWIN_DIR)
set(CMAKE_C_COMPILER clang-cl)
set(CMAKE_CXX_COMPILER clang-cl)
set(CMAKE_LINKER lld-link)
set(CMAKE_AR llvm-lib)
set(CMAKE_RC_COMPILER llvm-rc)
set(CMAKE_MT llvm-mt)
set(_flags "--target=x86_64-pc-windows-msvc -fuse-ld=lld-link /winsysroot ${XWIN_DIR}")
set(CMAKE_C_FLAGS_INIT "${_flags}")
set(CMAKE_CXX_FLAGS_INIT "${_flags}")
foreach(t EXE SHARED MODULE)
  set(CMAKE_${t}_LINKER_FLAGS_INIT "/winsysroot:${XWIN_DIR}")
endforeach()
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
# Never pick up the Linux raylib; the project falls back to FetchContent.
set(CMAKE_FIND_ROOT_PATH "${XWIN_DIR}")
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
# Run ctest through Wine when it is on PATH (nix dev shell provides it).
find_program(OBH_WINE NAMES wine64 wine)
if(OBH_WINE)
  set(CMAKE_CROSSCOMPILING_EMULATOR ${OBH_WINE})
endif()
