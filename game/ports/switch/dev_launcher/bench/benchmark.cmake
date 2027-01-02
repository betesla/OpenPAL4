# Included only by the opt-in Switch QA build. No bench sources in public builds.
target_sources(pal4_switch_vulkan_game PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/player_host.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/survey_runtime.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/battle_trial.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/story_trial.cpp")
target_compile_definitions(pal4_vulkan_host PRIVATE PAL4_SWITCH_BENCHMARK=1)
set_property(SOURCE "${root}/game/ports/switch/error_recovery.cpp"
    "${root}/game/app/sdl/main.cpp"
    APPEND PROPERTY COMPILE_DEFINITIONS PAL4_SWITCH_BENCHMARK=1)
add_executable(pal4_switch_bench_hub "${CMAKE_CURRENT_LIST_DIR}/hub.cpp"
    "${root}/launcher/core/import/data_import.cpp"
    "${root}/launcher/ports/switch/switch_data_import.cpp")
target_compile_features(pal4_switch_bench_hub PRIVATE cxx_std_20)
target_include_directories(pal4_switch_bench_hub PRIVATE "${root}")
target_link_libraries(pal4_switch_bench_hub PRIVATE nx)
set_target_properties(pal4_switch_bench_hub PROPERTIES SUFFIX ".elf")
set(hub_meta "${CMAKE_CURRENT_BINARY_DIR}/pal4-bench.nacp")
set(hub_nro "${CMAKE_CURRENT_BINARY_DIR}/pal4-bench.nro")
pal4_create_capture_nacp("${hub_meta}" "OpenPAL4 QA" "OpenPAL4" "1.0.0")
add_custom_command(OUTPUT "${hub_nro}"
    COMMAND "${DEVKITPRO}/tools/bin/elf2nro" "$<TARGET_FILE:pal4_switch_bench_hub>"
        "${hub_nro}" "--nacp=${hub_meta}" "--icon=${switch_icon}"
    DEPENDS pal4_switch_bench_hub "${hub_meta}" "${switch_icon}" VERBATIM)
add_custom_target(pal4_switch_bench_hub_nro DEPENDS "${hub_nro}")
