cmake_minimum_required(VERSION 3.22)
project(pal4_mod_s0_shader LANGUAGES CXX)

find_package(Vulkan REQUIRED)
find_path(SHADERC_INCLUDE shaderc/shaderc.hpp HINTS "$ENV{VULKAN_SDK}/Include" REQUIRED)
find_library(SHADERC_LIBRARY NAMES shaderc_shared HINTS "$ENV{VULKAN_SDK}/Lib" REQUIRED)
add_executable(mod_s0_shader main.cpp gpu.cpp)
target_compile_features(mod_s0_shader PRIVATE cxx_std_20)
target_include_directories(mod_s0_shader PRIVATE "${SHADERC_INCLUDE}")
target_link_libraries(mod_s0_shader PRIVATE Vulkan::Vulkan "${SHADERC_LIBRARY}")
# This separate executable is a cross-check only. It cannot replace the live
# shaderc path above: a precompiled module does not prove in-process compilation.
add_executable(mod_s0_check_arm EXCLUDE_FROM_ALL arm/readback.cpp gpu.cpp)
target_compile_features(mod_s0_check_arm PRIVATE cxx_std_20)
target_link_libraries(mod_s0_check_arm PRIVATE Vulkan::Vulkan)
if(WIN32)
    find_file(SHADERC_DLL shaderc_shared.dll HINTS "$ENV{VULKAN_SDK}/Bin" REQUIRED)
    target_link_libraries(mod_s0_shader PRIVATE Psapi)
    add_custom_command(TARGET mod_s0_shader POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${SHADERC_DLL}" "$<TARGET_FILE_DIR:mod_s0_shader>"
        VERBATIM)
endif()
