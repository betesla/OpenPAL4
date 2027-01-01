cmake_minimum_required(VERSION 3.22)
project(pal4_windows_vulkan LANGUAGES CXX)
include(CTest)
include(../../app/mods/Combat.cmake)
option(PAL4_VULKAN_MATERIAL_STUDY "Enable static Q01 material A/B captures in the Windows VK player" OFF)

# Keep the player and test executables in the platform build's configuration folder.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
if(PAL4_VULKAN_PLAYER)
    find_package(SDL2 CONFIG REQUIRED)
endif()
add_subdirectory(../../render/vulkan vulkan)
if(TARGET pal4_vulkan_chapter AND TARGET pal4_vulkan_rmlui AND TARGET pal4_vulkan_backend AND TARGET pal4_vulkan_sdl)
    include("../../app/sdl/vulkan_player_platform.cmake")
    pal4_add_vulkan_player_platform()
    include("../../tests/vulkan/player_contracts.cmake")
    pal4_add_vulkan_player_contracts()
endif()
if(BUILD_TESTING AND TARGET pal4_portable_arena AND TARGET pal4_portable_world)
    set(_navigation "${CMAKE_CURRENT_SOURCE_DIR}/../../../tools/portable/navigation")
    add_executable(pal4_navigation_geometry_probe EXCLUDE_FROM_ALL
        "${_navigation}/navigation_geometry_probe.cpp" "${_navigation}/wall_collision_replay.cpp")
    target_link_libraries(pal4_navigation_geometry_probe PRIVATE pal4_portable_arena pal4_portable_world)
    foreach(_contract IN ITEMS effect_document effect_playback dds_texture)
        if(NOT TARGET pal4_portable_${_contract}_tests)
            add_executable(pal4_portable_${_contract}_tests EXCLUDE_FROM_ALL
                ../../tests/graphics/${_contract}_tests.cpp)
            target_link_libraries(pal4_portable_${_contract}_tests PRIVATE pal4_portable_arena)
            add_test(NAME pal4_portable_${_contract}_contract COMMAND pal4_portable_${_contract}_tests)
        endif()
    endforeach()
    if(PAL4_MOD_COMBAT AND TARGET pal4_combat_skill_execution)
        foreach(_contract IN ITEMS combat_property_chain combat_skill_execution combat_probability_calculator
                                   combat_game_event_handler combat_report_preparer combat_reward_processor stunt_task)
            add_executable(pal4_mod_${_contract}_tests EXCLUDE_FROM_ALL
                ../../tests/combat/${_contract}_tests.cpp)
            target_link_libraries(pal4_mod_${_contract}_tests PRIVATE
                pal4_combat_skill_execution pal4_portable_chapter_host)
            target_include_directories(pal4_mod_${_contract}_tests PRIVATE ../..)
        endforeach()
        add_executable(pal4_mod_player_magic_learning_tests EXCLUDE_FROM_ALL
            ../../tests/gameplay/player_magic_learning_original_tests.cpp)
        target_link_libraries(pal4_mod_player_magic_learning_tests PRIVATE
            pal4_portable_chapter_host pal4_vulkan_player_platform)
        target_include_directories(pal4_mod_player_magic_learning_tests PRIVATE ../..)
        target_link_libraries(pal4_mod_combat_game_event_handler_tests PRIVATE pal4_chapter_combat_game_stats)
        target_link_libraries(pal4_mod_combat_report_preparer_tests PRIVATE pal4_chapter_combat_report)
        target_link_libraries(pal4_mod_combat_reward_processor_tests PRIVATE
            pal4_chapter_combat_rewards pal4_vulkan_player_platform)
        target_sources(pal4_mod_combat_skill_execution_tests PRIVATE
            ../../tests/combat/combat_skill_router_original_fixture.cpp)
        if(NOT TARGET pal4_original_actor_tests)
            add_executable(pal4_original_actor_tests EXCLUDE_FROM_ALL
                ../../tests/characters/original_actor_tests.cpp)
            target_link_libraries(pal4_original_actor_tests PRIVATE
                pal4_portable_actor pal4_portable_package pal4_portable_scene_data)
        endif()
        add_executable(pal4_mod_script_source_tests EXCLUDE_FROM_ALL
            ../../../tools/mods/library/gameplays/module_tests.cpp)
        target_link_libraries(pal4_mod_script_source_tests PRIVATE pal4_portable_script)
        target_include_directories(pal4_mod_script_source_tests PRIVATE ../..)
    endif()
    if(TARGET pal4_vulkan_rmlui)
        add_executable(pal4_frame_layers_tests EXCLUDE_FROM_ALL ../../tests/mods/frame_layers_tests.cpp)
        target_link_libraries(pal4_frame_layers_tests PRIVATE pal4_vulkan_rmlui)
        target_include_directories(pal4_frame_layers_tests PRIVATE ../..)
        add_test(NAME pal4_frame_layers COMMAND pal4_frame_layers_tests)
    endif()
    add_executable(pal4_portable_effect_h_xs013_original EXCLUDE_FROM_ALL
        ../../tests/graphics/effect_h_xs013_original.cpp)
    target_link_libraries(pal4_portable_effect_h_xs013_original PRIVATE pal4_portable_arena)
endif()
if(PAL4_VULKAN_PLAYER)
    include(player.cmake)
endif()
if(PAL4_MOD_COMBAT)
    include(../../core/mods/NativeSurface.cmake)
    pal4_enable_surface()
endif()
