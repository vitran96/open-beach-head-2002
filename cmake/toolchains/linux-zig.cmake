# Portable Linux x86_64 build: `zig cc` (pinned in mise.toml) targets an old glibc, raylib 5.5 is linked in, no nix paths in the result.
# Use: node scripts/build.mjs --linux   (the nix shell gives CMake and the X11/Wayland headers; GLFW opens those libraries at run time)
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
if(NOT OBH_ZIG)
  set(OBH_ZIG zig)
endif()
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES OBH_ZIG)
set(CMAKE_C_COMPILER ${OBH_ZIG} cc -target x86_64-linux-gnu.2.35)   # Ubuntu 22.04, Debian 12 and newer
set(CMAKE_C_FLAGS_INIT "-ffp-contract=off")   # as for clang-cl: constants round like the gcc build (L125)
set(CMAKE_EXE_LINKER_FLAGS_INIT "-Wl,--as-needed -Wl,-s")   # raylib names libGL but loads it at run time; -s: no debug info, it holds build paths
set(CMAKE_SKIP_RPATH ON)
set(CMAKE_DISABLE_FIND_PACKAGE_raylib ON)   # never the nix raylib
set(GLFW_BUILD_WAYLAND ON CACHE BOOL "" FORCE)
set(GLFW_BUILD_X11 ON CACHE BOOL "" FORCE)
# nix splits the X11 headers over packages; CMake's FindX11 only reports the one with X11/X.h
find_path(OBH_XLIB_INC X11/Xlib.h)
find_path(OBH_XRENDER_INC X11/extensions/Xrender.h)
find_path(OBH_XFIXES_INC X11/extensions/Xfixes.h)
set(CMAKE_C_STANDARD_INCLUDE_DIRECTORIES ${OBH_XLIB_INC} ${OBH_XRENDER_INC} ${OBH_XFIXES_INC})
