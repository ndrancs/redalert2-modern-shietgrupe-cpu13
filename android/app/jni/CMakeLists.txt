# SPDX-License-Identifier: GPL-3.0-or-later
# Android packaging for the native game: SDL3 from RA2_SDL_SOURCE and this
# repository's CMake project (which builds the game as libmain.so on Android).
cmake_minimum_required(VERSION 3.24)
project(ra2_android C CXX ASM)

# Gradle passes the Android build type's name as CMAKE_BUILD_TYPE. The
# Ares+Phobos lane's `aresDebug` is initialized from debug; an unknown name
# would silently get no configuration flags at all, so it is normalized to
# Debug - exactly the standard debug APK's native configuration.
if(NOT CMAKE_BUILD_TYPE MATCHES "^(Debug|Release|RelWithDebInfo|MinSizeRel)$")
  message(STATUS "build type '${CMAKE_BUILD_TYPE}' is not a CMake configuration: using Debug")
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

get_filename_component(RA2_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
add_subdirectory("${RA2_ROOT}" ra2)
