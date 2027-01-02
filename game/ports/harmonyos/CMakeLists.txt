# HarmonyOS (OpenHarmony arm64-v8a) native player build.
# Invoked by entry/src/main/cpp/CMakeLists.txt with PAL4_ROOT pointing at game/.
cmake_minimum_required(VERSION 3.22)
project(pal4_harmonyos LANGUAGES C CXX)

set(PAL4_OHOS ON)
add_compile_definitions(PAL4_OHOS=1)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(PAL4_VULKAN_PLAYER ON CACHE BOOL "" FORCE)
set(PAL4_VULKAN_SCENE ON CACHE BOOL "" FORCE)
set(PAL4_VULKAN_LIBRW ON CACHE BOOL "" FORCE)
set(PAL4_VULKAN_RMLUI ON CACHE BOOL "" FORCE)
set(PAL4_VULKAN_SDL ON CACHE BOOL "" FORCE)
set(PAL4_OPENAL_LOOPBACK_ONLY ON CACHE BOOL "" FORCE)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
# OHOS NDK libc++ 15 lacks several C++20 <algorithm> ranges overloads.
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-unused-command-line-argument -I${PAL4_ROOT}/ports/harmonyos/compat -include ${PAL4_ROOT}/ports/harmonyos/ranges_compat.h")

include("${CMAKE_CURRENT_LIST_DIR}/ohos_build_inputs.cmake")
set(PAL4_OHOS_GENERATED_SHADERS "${CMAKE_CURRENT_LIST_DIR}/generated_shaders" CACHE PATH
    "Directory containing the complete HarmonyOS shader snapshot")
set(PAL4_OHOS_REGENERATE_SHADERS AUTO CACHE STRING "Regenerate HarmonyOS shaders: AUTO, ON or OFF")
# Migrate the old BOOL cache entry without overriding an explicit ON/OFF choice.
set_property(CACHE PAL4_OHOS_REGENERATE_SHADERS PROPERTY TYPE STRING)
set_property(CACHE PAL4_OHOS_REGENERATE_SHADERS PROPERTY STRINGS AUTO ON OFF)
pal4_ohos_resolve_shaders("${PAL4_OHOS_REGENERATE_SHADERS}" "${PAL4_OHOS_GENERATED_SHADERS}"
    PAL4_OHOS_BUILD_SHADERS)
if(PAL4_OHOS_BUILD_SHADERS)
    find_program(PAL4_GLSLC NAMES glslc glslc.exe HINTS "$ENV{VULKAN_SDK}/Bin"
        NO_CMAKE_FIND_ROOT_PATH REQUIRED)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    message(STATUS "HarmonyOS: generating shaders with ${PAL4_GLSLC} and ${Python3_EXECUTABLE}")
else()
    message(STATUS "HarmonyOS: using shader snapshot from ${PAL4_OHOS_GENERATED_SHADERS}")
endif()

if(PAL4_HARMONY_PREFIX MATCHES "/sdl2compat$")
    set(PAL4_SDL2_PREFIX "${PAL4_HARMONY_PREFIX}")
else()
    set(PAL4_SDL2_PREFIX "${PAL4_HARMONY_PREFIX}/sdl2compat")
endif()
set(SDL2_DIR "${PAL4_SDL2_PREFIX}/lib/cmake/SDL2" CACHE PATH "" FORCE)
find_package(SDL2 CONFIG REQUIRED)

set(PAL4_OHOS_MIXER_ROOT "" CACHE PATH "Optional independent HarmonyOS SDL2_mixer prefix")
if(PAL4_OHOS_MIXER_ROOT)
    pal4_ohos_resolve_mixer(PAL4_MIXER_PREFIX "${PAL4_OHOS_MIXER_ROOT}")
else()
    pal4_ohos_resolve_mixer(PAL4_MIXER_PREFIX "${PAL4_SDL2_PREFIX}"
        "${CMAKE_CURRENT_LIST_DIR}/thirdparty/ohos-arm64-v8a" ${PAL4_BUILDENV_SDL2COMPAT})
endif()
add_library(SDL2::SDL2_mixer SHARED IMPORTED)
set_target_properties(SDL2::SDL2_mixer PROPERTIES
    IMPORTED_LOCATION "${PAL4_MIXER_PREFIX}/lib/libSDL2_mixer-2.0.so.0"
    INTERFACE_INCLUDE_DIRECTORIES "${PAL4_MIXER_PREFIX}/include/SDL2")

# Shared player pipeline (same as Android/Windows Vulkan ports).
add_subdirectory("${PAL4_ROOT}/render/vulkan" "${CMAKE_CURRENT_BINARY_DIR}/vulkan" EXCLUDE_FROM_ALL)
include("${PAL4_ROOT}/app/sdl/vulkan_player_platform.cmake")
pal4_add_vulkan_player_platform()
include("${PAL4_ROOT}/app/sdl/global_state.cmake")
include("${PAL4_ROOT}/app/sdl/vulkan_player.cmake")

# Reuse the shared Vulkan target's SPIR-V outputs. Depend on both the producing
# target (cross-directory ordering) and the files (incremental regeneration).
set(PAL4_SHADER_HEADER "${CMAKE_CURRENT_BINARY_DIR}/ohos_shaders.h")
if(PAL4_OHOS_BUILD_SHADERS)
    set(PAL4_SHADER_BIN "${CMAKE_CURRENT_BINARY_DIR}/vulkan")
    list(TRANSFORM PAL4_OHOS_EMBEDDED_SPV PREPEND "${PAL4_SHADER_BIN}/" OUTPUT_VARIABLE PAL4_SHADER_SPV)
    add_custom_command(OUTPUT "${PAL4_SHADER_HEADER}"
        COMMAND "${CMAKE_COMMAND}"
            "-DPYTHON=${Python3_EXECUTABLE}"
            "-DSHADER_DIR=${PAL4_SHADER_BIN}"
            "-DOUT=${PAL4_SHADER_HEADER}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/gen_shaders_header.cmake"
        DEPENDS pal4-vulkan-atomic-shaders ${PAL4_SHADER_SPV}
            "${CMAKE_CURRENT_SOURCE_DIR}/gen_shaders_header.cmake"
            "${CMAKE_CURRENT_SOURCE_DIR}/gen_shaders_header.py"
        VERBATIM)
else()
    add_custom_command(OUTPUT "${PAL4_SHADER_HEADER}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PAL4_OHOS_GENERATED_SHADERS}/ohos_shaders.h" "${PAL4_SHADER_HEADER}"
        DEPENDS "${PAL4_OHOS_GENERATED_SHADERS}/ohos_shaders.h" VERBATIM)
endif()

# OHOS has no native OpenAL output device. Feed 3D combat audio into SDL_mixer's
# postmix through AL_SOFT_loopback, exactly like the Switch port.
target_sources(pal4_chapter_combat_audio PRIVATE
    "${PAL4_ROOT}/media/audio/openal_mixer_bridge.cpp")
target_compile_definitions(pal4_chapter_combat_audio PRIVATE PAL4_COMBAT_SDL_MIXER_LOOPBACK=1)
target_link_libraries(pal4_chapter_combat_audio PRIVATE SDL2::SDL2 SDL2::SDL2_mixer)
target_compile_options(OpenAL PRIVATE -ftls-model=local-exec)

add_library(main SHARED
    harmony_player_host.cpp
    ohos_sdl_vulkan_host.cpp
    "${PAL4_SHADER_HEADER}")
target_include_directories(main PRIVATE
    "${PAL4_ROOT}"
    "${PAL4_ROOT}/app/sdl"
    "${PAL4_ROOT}/tests/routes"
    "${CMAKE_CURRENT_BINARY_DIR}"
    "${PAL4_FFMPEG_ROOT}/include")
# Also produce the standalone water shader so a clean build yields all snapshot inputs.
add_dependencies(main pal4-vulkan-atomic-shaders pal4-vulkan-water-shader)
pal4_add_sdl_global_state(SDL2::SDL2)
pal4_add_sdl_vulkan_player(main)
target_compile_definitions(main PRIVATE
    PAL4_TEST_VERSION="harmonyos-vulkan"
    PAL4_OHOS=1
    VK_USE_PLATFORM_OHOS=1)
foreach(component avformat avcodec swscale swresample avutil)
    target_link_libraries(main PRIVATE "${PAL4_FFMPEG_ROOT}/lib/lib${component}.a")
endforeach()
target_link_libraries(main PRIVATE
    SDL2::SDL2_mixer
    hilog_ndk.z native_window z m
    "-Wl,-z,max-page-size=16384"
    "-Wl,--exclude-libs,ALL")
# DevEco CMake builds with -g; strip debug symbols from the shipped .so so the
# HAP stays ~50 MB instead of ~600 MB (dynamic exports for SDL_main are kept).
target_link_options(main PRIVATE "-Wl,-s")
