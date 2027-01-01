cmake_minimum_required(VERSION 3.27)
project(s0_arm_shader LANGUAGES CXX C)
# Compile the same source fragments in a standalone ARM process, with no SDK
# executables, Python or shader tools needed on the target.
include(FetchContent)
foreach(option BUILD_EXTERNAL GLSLANG_TESTS GLSLANG_ENABLE_INSTALL ENABLE_OPT
    ENABLE_HLSL ENABLE_PCH ENABLE_GLSLANG_BINARIES ENABLE_SPVREMAPPER)
  set(${option} OFF CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(glslang
  URL https://codeload.github.com/KhronosGroup/glslang/tar.gz/refs/tags/15.1.0
  URL_HASH SHA256=4bdcd8cdb330313f0d4deed7be527b0ac1c115ff272e492853a6e98add61b4bc)
FetchContent_MakeAvailable(glslang)
add_executable(s0-compile compile.cpp)
target_compile_features(s0-compile PRIVATE cxx_std_17)
target_include_directories(s0-compile PRIVATE "${glslang_SOURCE_DIR}")
target_link_libraries(s0-compile PRIVATE glslang glslang-default-resource-limits)
