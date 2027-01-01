# Windows executable and its redistributable runtime files.
if(NOT TARGET pal4_vulkan_player_platform)
    message(FATAL_ERROR "PAL4_VULKAN_PLAYER requires PAL4_VULKAN_SCENE, PAL4_VULKAN_RMLUI and PAL4_VULKAN_SDL")
endif()
set(PAL4_SDL_MIXER_ROOT "" CACHE PATH "SDL2_mixer 2.x VC development package root")
set(PAL4_MPV_ROOT "" CACHE PATH "libmpv development package root")
find_path(PAL4_SDL_MIXER_INCLUDE SDL_mixer.h HINTS "${PAL4_SDL_MIXER_ROOT}/include" REQUIRED)
find_library(PAL4_SDL_MIXER_LIBRARY NAMES SDL2_mixer HINTS "${PAL4_SDL_MIXER_ROOT}/lib/x64" REQUIRED)
find_file(PAL4_SDL_MIXER_DLL NAMES SDL2_mixer.dll HINTS "${PAL4_SDL_MIXER_ROOT}/lib/x64" REQUIRED)
find_path(PAL4_MPV_INCLUDE mpv/client.h HINTS "${PAL4_MPV_ROOT}/include" REQUIRED)
find_library(PAL4_MPV_LIBRARY NAMES mpv libmpv mpv-2 HINTS "${PAL4_MPV_ROOT}/lib" "${PAL4_MPV_ROOT}" REQUIRED)
find_file(PAL4_MPV_DLL NAMES libmpv-2.dll mpv-2.dll HINTS "${PAL4_MPV_ROOT}" "${PAL4_MPV_ROOT}/bin" REQUIRED)
include(../../app/sdl/global_state.cmake)
include(../../app/sdl/vulkan_player.cmake)

if(PAL4_MOD_COMBAT)
    add_executable(pal4_mod_audio_tests EXCLUDE_FROM_ALL
        ../../tests/mods/scene_audio_sdl_test.cpp ../../media/audio/scene_audio.cpp)
    target_compile_features(pal4_mod_audio_tests PRIVATE cxx_std_20)
    target_compile_definitions(pal4_mod_audio_tests PRIVATE SDL_MAIN_HANDLED)
    target_include_directories(pal4_mod_audio_tests PRIVATE ../.. "${PAL4_SDL_MIXER_INCLUDE}")
    target_link_libraries(pal4_mod_audio_tests PRIVATE SDL2::SDL2 "${PAL4_SDL_MIXER_LIBRARY}")
endif()
pal4_add_sdl_global_state(SDL2::SDL2)
add_executable(pal4-windows-vulkan EXCLUDE_FROM_ALL)
pal4_add_sdl_vulkan_player(pal4-windows-vulkan)
if(PAL4_MOD_COMBAT)
    include("${CMAKE_CURRENT_LIST_DIR}/../../app/mods/Room.cmake")
    pal4_room(pal4-windows-vulkan)
    set(_mod_host_sources "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/dev_frame.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/dev_observation.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/battle_session.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/chapter_timeline.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/chapter_extensions.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/dynamic_world.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/combat_rate.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/formation_control.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/reward_session.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/story_rules.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/story_patch.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/story_actions.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/story_nodes.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/story_content.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/modal_view.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/wardrobe_panel.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/actor_snapshot.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/sdl/scene_fx.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/sdl/presentation_pack.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../media/audio/scene_audio.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/story_replay.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/economy_rules.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/economy_replay.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/manager_bridge.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/world/view.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/ghost_client.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/ghost_session.cpp"
                          "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/render_session.cpp")
    target_sources(pal4-windows-vulkan PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../app/sdl/material_world.cpp")
    target_include_directories(pal4-windows-vulkan PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../third_party/lodepng" "${PAL4_MOD_DEPS}")
    target_sources(pal4-windows-vulkan PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/../../app/sdl/recorder_session.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/actorfx_session.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../../app/mods/locomotion_session.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../../app/sdl/read_headroom.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../../core/extensions/locomotion/motion.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../../core/extensions/locomotion/feet.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../../app/sdl/recorder_windows.cpp")
    target_link_libraries(pal4-windows-vulkan PRIVATE mfuuid ole32)
    add_executable(pal4_typeface_ink_tests EXCLUDE_FROM_ALL
        "${CMAKE_CURRENT_LIST_DIR}/../../tests/mods/typeface_ink_tests.cpp")
    target_link_libraries(pal4_typeface_ink_tests PRIVATE pal4_rmlui_host)
    target_include_directories(pal4_typeface_ink_tests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../..")
    target_compile_features(pal4_typeface_ink_tests PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(pal4_typeface_ink_tests PRIVATE /utf-8)
    endif()
    add_executable(pal4_recorder_tests EXCLUDE_FROM_ALL
        "${CMAKE_CURRENT_LIST_DIR}/../../tests/mods/recorder_tests.cpp")
    target_include_directories(pal4_recorder_tests PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../..")
    target_compile_features(pal4_recorder_tests PRIVATE cxx_std_20)
    set_property(SOURCE "${CMAKE_CURRENT_LIST_DIR}/../../render/vulkan/draw.cpp" APPEND PROPERTY
        COMPILE_DEFINITIONS PAL4_VULKAN_SCENE_INSPECTOR=1)
    list(APPEND _mod_host_sources "${CMAKE_CURRENT_LIST_DIR}/../../core/mods/ui_system.cpp")
    target_sources(pal4-windows-vulkan PRIVATE ${_mod_host_sources})
    target_link_libraries(pal4-windows-vulkan PRIVATE pal4_mod_presentation pal4_mod_render)
    pal4_copy_mod_compiler(pal4-windows-vulkan)
    if(MSVC)
        target_link_options(pal4-windows-vulkan PRIVATE "/MAP:${CMAKE_BINARY_DIR}/mod-player.map")
    endif()
    set_property(SOURCE ${_mod_host_sources} APPEND PROPERTY INCLUDE_DIRECTORIES "${PAL4_MOD_DEPS}")
endif()
target_sources(pal4-windows-vulkan PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../../app/sdl/landscape_review.cpp")
target_sources(pal4-windows-vulkan PRIVATE "${CMAKE_CURRENT_LIST_DIR}/player_host.cpp" "${CMAKE_CURRENT_LIST_DIR}/feedback_upload.cpp")
set(_repo "${CMAKE_CURRENT_LIST_DIR}/../../..")
set(_launcher "${_repo}/launcher")
include("${_launcher}/build_info.cmake")
pal4_launcher_build_info(pal4-windows-vulkan)
target_sources(pal4-windows-vulkan PRIVATE
    "${_launcher}/ports/windows/launcher.cpp" "${_launcher}/ports/windows/jobs.cpp"
    "${_launcher}/ports/windows/crash.cpp" "${_launcher}/ports/windows/paint.cpp"
    "${_launcher}/core/update/update_manifest.cpp" "${_launcher}/core/import/data_import.cpp")
target_include_directories(pal4-windows-vulkan PRIVATE "${_repo}" "${_repo}/game")
target_link_libraries(pal4-windows-vulkan PRIVATE gdiplus comctl32 uuid)
set(PAL4_WINDOWS_UPDATE_REPOSITORY "betesla/OpenPAL4" CACHE STRING "Gitee owner/repository for Windows updates")
# Keep explicit -D overrides, but don't pin a file-derived version in CMakeCache.
if(NOT DEFINED PAL4_LAUNCHER_VERSION)
    pal4_read_port_version(windows PAL4_LAUNCHER_VERSION)
endif()
target_compile_definitions(pal4-windows-vulkan PRIVATE PAL4_WINDOWS_UPDATE_REPOSITORY="${PAL4_WINDOWS_UPDATE_REPOSITORY}" PAL4_LAUNCHER_VERSION="${PAL4_LAUNCHER_VERSION}")
target_compile_definitions(pal4-windows-vulkan PRIVATE PAL4_TEST_VERSION="windows-vulkan-experimental")
target_include_directories(pal4-windows-vulkan PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}" "${PAL4_SDL_MIXER_INCLUDE}" "${PAL4_MPV_INCLUDE}")
target_link_libraries(pal4-windows-vulkan PRIVATE "${PAL4_SDL_MIXER_LIBRARY}" "${PAL4_MPV_LIBRARY}" winhttp bcrypt advapi32 shell32 ole32 comdlg32)
add_dependencies(pal4-windows-vulkan pal4-vulkan-atomic-shaders)
get_target_property(shader_dir pal4-vulkan-atomic-shaders BINARY_DIR)
if(PAL4_VULKAN_MATERIAL_STUDY)
    target_sources(pal4-windows-vulkan PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/../../app/sdl/material_world.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../../app/sdl/material_review.cpp")
    target_compile_definitions(pal4-windows-vulkan PRIVATE PAL4_VULKAN_MATERIAL_STUDY)
    add_dependencies(pal4-windows-vulkan pal4-vulkan-study-shader)
    set_property(TARGET pal4-windows-vulkan APPEND PROPERTY LINK_DEPENDS "${shader_dir}/material_study.frag.spv")
    add_custom_command(TARGET pal4-windows-vulkan POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${shader_dir}/material_study.frag.spv" "$<TARGET_FILE_DIR:pal4-windows-vulkan>")
endif()
add_custom_command(TARGET pal4-windows-vulkan POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${shader_dir}/atomic_basic.vert.spv" "$<TARGET_FILE_DIR:pal4-windows-vulkan>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${shader_dir}/atomic_basic.frag.spv" "$<TARGET_FILE_DIR:pal4-windows-vulkan>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${shader_dir}/combat_oldtv.frag.spv" "$<TARGET_FILE_DIR:pal4-windows-vulkan>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${shader_dir}/scene_invert.frag.spv" "$<TARGET_FILE_DIR:pal4-windows-vulkan>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${shader_dir}/scene_blur.frag.spv" "$<TARGET_FILE_DIR:pal4-windows-vulkan>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:SDL2::SDL2>" "$<TARGET_FILE_DIR:pal4-windows-vulkan>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${PAL4_SDL_MIXER_DLL}" "$<TARGET_FILE_DIR:pal4-windows-vulkan>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${PAL4_MPV_DLL}" "$<TARGET_FILE_DIR:pal4-windows-vulkan>")
# The official VC package keeps the dynamically loaded tracker decoder
# separate from SDL2_mixer.dll; deploy it with its matching license.
get_filename_component(PAL4_SDL_MIXER_DLL_DIR "${PAL4_SDL_MIXER_DLL}" DIRECTORY)
foreach(PAL4_SDL_MIXER_OPTIONAL_FILE IN ITEMS
    "${PAL4_SDL_MIXER_DLL_DIR}/optional/libxmp.dll"
    "${PAL4_SDL_MIXER_DLL_DIR}/optional/LICENSE.xmp.txt")
    if(NOT EXISTS "${PAL4_SDL_MIXER_OPTIONAL_FILE}")
        message(FATAL_ERROR "SDL2_mixer tracker runtime prerequisite missing: ${PAL4_SDL_MIXER_OPTIONAL_FILE}")
    endif()
    set_property(TARGET pal4-windows-vulkan APPEND PROPERTY LINK_DEPENDS "${PAL4_SDL_MIXER_OPTIONAL_FILE}")
    add_custom_command(TARGET pal4-windows-vulkan POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${PAL4_SDL_MIXER_OPTIONAL_FILE}" "$<TARGET_FILE_DIR:pal4-windows-vulkan>")
endforeach()
if(MSVC)
    target_compile_options(pal4-windows-vulkan PRIVATE /utf-8)
endif()
if(BUILD_TESTING)
    add_executable(pal4_windows_launcher_contract EXCLUDE_FROM_ALL
        "${_launcher}/ports/windows/tests/windows_launcher_tests.cpp" "${_launcher}/ports/windows/crash.cpp")
    target_include_directories(pal4_windows_launcher_contract PRIVATE "${_repo}" "${_repo}/game")
    target_link_libraries(pal4_windows_launcher_contract PRIVATE winhttp bcrypt shell32 advapi32)
    target_compile_options(pal4_windows_launcher_contract PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_compile_features(pal4_windows_launcher_contract PRIVATE cxx_std_20)
    add_test(NAME pal4_windows_launcher_contract COMMAND pal4_windows_launcher_contract)
    add_executable(pal4_vk_player_options_tests EXCLUDE_FROM_ALL
        ../../tests/vulkan/player_options_tests.cpp ../../app/sdl/vulkan_player_options.cpp)
    target_link_libraries(pal4_vk_player_options_tests PRIVATE
        pal4_sdl_global_state pal4_vulkan_player_platform)
    if(MSVC)
        target_compile_options(pal4_vk_player_options_tests PRIVATE /utf-8)
    endif()
    add_test(NAME pal4_vk_player_options COMMAND pal4_vk_player_options_tests)
endif()
