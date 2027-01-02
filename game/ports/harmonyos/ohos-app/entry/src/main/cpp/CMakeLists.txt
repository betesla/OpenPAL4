# HarmonyOS 入口库 libmain.so：由 SDL3 OHOS 后端在 XComponent 就绪后 dlopen。
# 实际游戏逻辑来自 OpenPAL4 共享 Vulkan 播放器（game/ports/harmonyos）。
cmake_minimum_required(VERSION 3.22)
project(pal4_harmonyos_main LANGUAGES C CXX)

set(PAL4_PORT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../..")
set(PAL4_ROOT "${PAL4_PORT_ROOT}/../..")

# Prebuilt OHOS arm64-v8a dependencies.
# Project-local snapshots under game/ports/harmonyos/thirdparty/prebuilt are
# preferred so rebuilding or patching these dependencies never affects other
# projects sharing F:\BuildEnv. PAL4_BUILDENV_ROOT is kept as a fallback.
set(PAL4_LOCAL_PREBUILT "${PAL4_PORT_ROOT}/thirdparty/prebuilt")
if(NOT DEFINED PAL4_BUILDENV_ROOT)
    if(DEFINED ENV{PAL4_BUILDENV_ROOT})
        set(PAL4_BUILDENV_ROOT "$ENV{PAL4_BUILDENV_ROOT}")
    else()
        set(PAL4_BUILDENV_ROOT "F:/BuildEnv")
    endif()
endif()

function(pal4_prefer_local OUT_VAR LOCAL_PATH BUILDENV_PATH)
    if(EXISTS "${LOCAL_PATH}")
        set(${OUT_VAR} "${LOCAL_PATH}" PARENT_SCOPE)
    else()
        set(${OUT_VAR} "${BUILDENV_PATH}" PARENT_SCOPE)
    endif()
endfunction()

set(PAL4_BUILDENV_SDL2COMPAT
    "${PAL4_BUILDENV_ROOT}/ThirdParty/OHOS_Prebuilt/Diablo/thirdparty-out/arm64-v8a/sdl2compat")
pal4_prefer_local(PAL4_SDL2COMPAT_ROOT
    "${PAL4_LOCAL_PREBUILT}/sdl2compat" "${PAL4_BUILDENV_SDL2COMPAT}")
set(PAL4_HARMONY_PREFIX "${PAL4_SDL2COMPAT_ROOT}")

pal4_prefer_local(PAL4_FFMPEG_ROOT
    "${PAL4_LOCAL_PREBUILT}/FFmpeg"
    "${PAL4_BUILDENV_ROOT}/ThirdParty/OHOS_Prebuilt/FFmpeg/thirdparty-out/arm64-v8a/openswd3e")

pal4_prefer_local(PAL4_OPENAL_ARCHIVE
    "${PAL4_LOCAL_PREBUILT}/sources/openal-soft-pinned.tar.gz"
    "${PAL4_BUILDENV_ROOT}/download/openpal4-deps/openal-soft-pinned.tar.gz")
pal4_prefer_local(FETCHCONTENT_SOURCE_DIR_PAL4_OPENAL_SOFT
    "${PAL4_LOCAL_PREBUILT}/sources/openal-soft-src/openal-soft-dc7d7054a5b4f3bec1dc23a42fd616a0847af948"
    "${PAL4_BUILDENV_ROOT}/download/openpal4-deps/openal-soft-src/openal-soft-dc7d7054a5b4f3bec1dc23a42fd616a0847af948")
pal4_prefer_local(FETCHCONTENT_SOURCE_DIR_PAL4_FREETYPE
    "${PAL4_LOCAL_PREBUILT}/sources/freetype-src/freetype-VER-2-13-3"
    "${PAL4_BUILDENV_ROOT}/download/openpal4-deps/freetype-src/freetype-VER-2-13-3")

add_subdirectory("${PAL4_PORT_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/pal4_harmonyos")

# OHOS toolchain uses Clang 15, which enables -Wfloat-to-int-overflow by default.
# Core game targets compile with -Werror, so explicit float->int casts across the
# portable codebase become hard errors. Disable only this pedantic diagnostic for
# OHOS builds by appending it AFTER each target's -Wall/-Werror (a directory-level
# add_compile_options would be placed before them and get overridden). Desktop
# builds are unaffected.
if(CMAKE_SYSTEM_NAME STREQUAL "OHOS")
    function(pal4_allow_float_to_int_casts_in_dir _dir)
        get_property(_targets DIRECTORY "${_dir}" PROPERTY BUILDSYSTEM_TARGETS)
        foreach(_t IN LISTS _targets)
            get_target_property(_type "${_t}" TYPE)
            if(_type MATCHES "^(STATIC|SHARED|MODULE|OBJECT)_LIBRARY$|^EXECUTABLE$")
                # -Wno-unknown-warning-option keeps older OHOS Clang builds (which do
                # not know this diagnostic) from turning it into -Werror while newer
                # Clang 15 toolchains still get the float->int diagnostic suppressed.
                target_compile_options("${_t}" PRIVATE -Wno-unknown-warning-option -Wno-float-to-int-overflow)
            endif()
        endforeach()
        get_property(_subdirs DIRECTORY "${_dir}" PROPERTY SUBDIRECTORIES)
        foreach(_sub IN LISTS _subdirs)
            pal4_allow_float_to_int_casts_in_dir("${_sub}")
        endforeach()
    endfunction()
    pal4_allow_float_to_int_casts_in_dir("${CMAKE_CURRENT_SOURCE_DIR}")
endif()

# ArkTS -> SDL3 input injection bridge. XComponent touches do not become SDL
# mouse events on HarmonyOS; the NAPI module forwards them to SDL_PushEvent.
pal4_prefer_local(PAL4_SDL3_INCLUDE
    "${PAL4_LOCAL_PREBUILT}/SDL3-shared/include"
    "${PAL4_BUILDENV_ROOT}/ThirdParty/OHOS_Prebuilt/Diablo/thirdparty-out/arm64-v8a/SDL3-shared/include")
add_library(pal4input SHARED pal4_input.cpp)
target_include_directories(pal4input PRIVATE "${PAL4_SDL3_INCLUDE}")
# SDL3 symbols are resolved at runtime from the already loaded libSDL3.so.
target_link_libraries(pal4input PRIVATE libace_napi.z.so hilog_ndk.z dl)

# [PAL4_OHOS 路线] Steam depot codec bridge (7-Zip public-domain LZMA1 + zlib inflate/checksums).
add_library(steam_codec SHARED
    steam_codec/steam_codec.cpp
    steam_codec/lzma/LzmaDec.c
    steam_codec/zlib/adler32.c
    steam_codec/zlib/crc32.c
    steam_codec/zlib/inflate.c
    steam_codec/zlib/inffast.c
    steam_codec/zlib/inftrees.c
    steam_codec/zlib/zutil.c)
target_include_directories(steam_codec PRIVATE steam_codec/lzma steam_codec/zlib)
target_link_libraries(steam_codec PRIVATE libace_napi.z.so hilog_ndk.z)
