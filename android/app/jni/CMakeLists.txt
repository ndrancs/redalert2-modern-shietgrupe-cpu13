# Android packaging for the native game: SDL3 from RA2_SDL_SOURCE and this
# repository's CMake project (which builds the game as libmain.so on Android).
cmake_minimum_required(VERSION 3.24)
project(ra2_android C CXX ASM)

get_filename_component(RA2_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
add_subdirectory("${RA2_ROOT}" ra2)
