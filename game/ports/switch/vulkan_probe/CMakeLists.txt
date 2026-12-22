cmake_minimum_required(VERSION 3.24)
project(pal4_switch_vulkan_probe LANGUAGES CXX)
if(NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64" OR NOT EXISTS "${NVK_ARCHIVE}" OR NOT EXISTS "${VULKAN_HEADERS}/vulkan/vulkan.h")
    message(FATAL_ERROR "Use Switch.cmake and set NVK_ARCHIVE and VULKAN_HEADERS")
endif()
add_executable(pal4_switch_vulkan_probe main.cpp offscreen_draw.cpp)
target_compile_features(pal4_switch_vulkan_probe PRIVATE cxx_std_17)
target_include_directories(pal4_switch_vulkan_probe PRIVATE "${VULKAN_HEADERS}")
target_link_libraries(pal4_switch_vulkan_probe PRIVATE "${NVK_ARCHIVE}" nx)
add_custom_command(TARGET pal4_switch_vulkan_probe POST_BUILD
    COMMAND "${DEVKITPRO}/tools/bin/elf2nro" "$<TARGET_FILE:pal4_switch_vulkan_probe>"
        "${CMAKE_CURRENT_BINARY_DIR}/pal4_switch_vulkan_probe.nro" VERBATIM)


find_program(GLSLANG_VALIDATOR glslangValidator REQUIRED)
foreach(stage vert frag)
    set(shader "${CMAKE_CURRENT_SOURCE_DIR}/../../../render/vulkan/atomic_basic.${stage}")
    set(header "${CMAKE_CURRENT_BINARY_DIR}/atomic_basic_${stage}.h")
    add_custom_command(OUTPUT "${header}"
        COMMAND "${GLSLANG_VALIDATOR}" -V -DPAL4_VULKAN_PROBE=1 --vn atomic_basic_${stage} -o "${header}" "${shader}"
        DEPENDS "${shader}" VERBATIM)
    target_sources(pal4_switch_vulkan_probe PRIVATE "${header}")
endforeach()
target_include_directories(pal4_switch_vulkan_probe PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
