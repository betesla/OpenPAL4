cmake_minimum_required(VERSION 3.26)
project(pal4_android LANGUAGES C CXX)
option(PAL4_ANDROID_MODS "Enable the shared VK MOD host for Android" OFF)
set(PAL4_ANDROID_SHADERC "" CACHE FILEPATH "Target ABI's NDK libshaderc_combined.a")
if(NOT PAL4_ANDROID_SHADERC AND EXISTS "${PAL4_MOD_DEPS}/android/${ANDROID_ABI}/libshaderc_combined.a")
    set(PAL4_ANDROID_SHADERC "${PAL4_MOD_DEPS}/android/${ANDROID_ABI}/libshaderc_combined.a")
endif()
# Auto-discover the ABI compiler. An explicit requirement must not silently
# produce a build that accepts shader packages but never runs their stages.
if(PAL4_ANDROID_MODS AND PAL4_ANDROID_MOD_RENDER AND NOT PAL4_ANDROID_SHADERC)
    message(FATAL_ERROR "Missing Android shader compiler; run tools/mods/android/shaderc.ps1 first")
endif()
set(PAL4_ANDROID_MOD_RENDER OFF)
if(PAL4_ANDROID_MODS AND PAL4_ANDROID_SHADERC)
    if(NOT EXISTS "${PAL4_ANDROID_SHADERC}")
        message(FATAL_ERROR "Missing Android shader compiler: ${PAL4_ANDROID_SHADERC}")
    endif()
    set(PAL4_ANDROID_MOD_RENDER ON)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/vulkan_backend.cmake")

add_subdirectory("${PORTS_ROOT}/../../launcher/ports/android" "${CMAKE_CURRENT_BINARY_DIR}/launcher")

if(PAL4_ANDROID_MODS)
    include("${PORTS_ROOT}/../app/mods/Room.cmake")
    pal4_room(pal4_android)
    # Optional device-only decode check. Keep the executable out of the APK.
    add_executable(pal4_mod_movie_stream_tests EXCLUDE_FROM_ALL
        "${PORTS_ROOT}/../tests/mods/movie_stream_probe.cpp"
        "${PORTS_ROOT}/../media/video/ffmpeg/bink_decoder.cpp")
    target_compile_definitions(pal4_mod_movie_stream_tests PRIVATE PAL4_ANDROID_MODS=1)
    target_include_directories(pal4_mod_movie_stream_tests PRIVATE "${ffmpegAbi}/include")
    target_link_libraries(pal4_mod_movie_stream_tests PRIVATE pal4_mod_core pal4_portable_package)
    foreach(component avformat avcodec swscale swresample avutil)
        target_link_libraries(pal4_mod_movie_stream_tests PRIVATE "${ffmpegAbi}/lib/lib${component}.a")
    endforeach()
    target_link_libraries(pal4_mod_movie_stream_tests PRIVATE z m mediandk dl log)
    # core/CMakeLists adds the same host, interpreter adapter and verifier as VK.
    target_link_options(pal4_combat_host PRIVATE "LINKER:-z,max-page-size=16384")
    target_compile_definitions(pal4_android PRIVATE PAL4_ANDROID_MODS=1)
    target_link_libraries(pal4_android PRIVATE mediandk dl)
    target_include_directories(pal4_android PRIVATE "${PORTS_ROOT}/../third_party/lodepng" "${PAL4_MOD_DEPS}")
    target_sources(pal4_android PRIVATE
        "${PORTS_ROOT}/../app/sdl/recorder_session.cpp"
        "${PORTS_ROOT}/../app/mods/actorfx_session.cpp"
        "${PORTS_ROOT}/../app/mods/locomotion_session.cpp"
        "${PORTS_ROOT}/../app/sdl/read_headroom.cpp"
        "${PORTS_ROOT}/../core/extensions/locomotion/motion.cpp"
        "${PORTS_ROOT}/../core/extensions/locomotion/feet.cpp"
        "${PORTS_ROOT}/../app/sdl/recorder_android.cpp")
    target_sources(pal4_android PRIVATE android_mod_assets.cpp
        "${PORTS_ROOT}/../app/mods/dev_frame.cpp"
        "${PORTS_ROOT}/../app/mods/dev_observation.cpp"
        "${PORTS_ROOT}/../app/mods/battle_session.cpp"
        "${PORTS_ROOT}/../app/mods/chapter_timeline.cpp"
        "${PORTS_ROOT}/../app/mods/chapter_extensions.cpp"
        "${PORTS_ROOT}/../app/mods/dynamic_world.cpp"
        "${PORTS_ROOT}/../app/mods/combat_rate.cpp"
        "${PORTS_ROOT}/../app/mods/formation_control.cpp"
        "${PORTS_ROOT}/../app/mods/reward_session.cpp"
        "${PORTS_ROOT}/../app/mods/story_rules.cpp"
        "${PORTS_ROOT}/../app/mods/story_patch.cpp"
        "${PORTS_ROOT}/../app/mods/story_actions.cpp"
        "${PORTS_ROOT}/../app/mods/story_nodes.cpp"
        "${PORTS_ROOT}/../app/mods/story_content.cpp"
        "${PORTS_ROOT}/../app/mods/modal_view.cpp"
        "${PORTS_ROOT}/../app/mods/wardrobe_panel.cpp"
        "${PORTS_ROOT}/../app/mods/actor_snapshot.cpp"
        "${PORTS_ROOT}/../app/sdl/scene_fx.cpp"
        "${PORTS_ROOT}/../app/sdl/presentation_pack.cpp"
        "${PORTS_ROOT}/../media/audio/scene_audio.cpp"
        "${PORTS_ROOT}/../app/mods/economy_rules.cpp"
        "${PORTS_ROOT}/../app/mods/world/view.cpp")
    if(PAL4_ANDROID_MOD_RENDER)
        target_sources(pal4_android PRIVATE "${PORTS_ROOT}/../app/mods/render_session.cpp")
        target_compile_definitions(pal4_android PRIVATE PAL4_ANDROID_MOD_RENDER=1)
        target_compile_definitions(pal4_vulkan_player_platform PRIVATE PAL4_VULKAN_SCENE_INSPECTOR=1)
        target_link_libraries(pal4_android PRIVATE pal4_mod_render)
    endif()
    target_sources(pal4_launcher PRIVATE "${PORTS_ROOT}/../../launcher/ports/android/jni/launcher_mod_jni.cpp")
    target_link_libraries(pal4_launcher PRIVATE pal4_mod_adapter z log)
    target_link_libraries(pal4_android PRIVATE pal4_mod_core pal4_combat_host pal4_mod_presentation)
    include("${PORTS_ROOT}/../core/mods/NativeSurface.cmake")
    pal4_enable_surface()
endif()
