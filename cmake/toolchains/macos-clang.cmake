# macOS (Apple clang). Native build needs no toolchain file; use this to pin the target or to
# cross-build the other architecture: -DOBH_OSX_ARCH=arm64|x86_64
# cmake -S . -B out/build-mac -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/macos-clang.cmake
set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_C_COMPILER clang)
if(NOT OBH_OSX_ARCH)
  set(OBH_OSX_ARCH ${CMAKE_HOST_SYSTEM_PROCESSOR})
endif()
set(CMAKE_OSX_ARCHITECTURES ${OBH_OSX_ARCH} CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET 11.0 CACHE STRING "")
