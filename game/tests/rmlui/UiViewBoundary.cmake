# Compile public view contracts without RmlUi, CEGUI, platform, or renderer
# include paths/libraries. Each header has its own translation unit so another
# header cannot hide an accidental dependency. This is a compile gate, not a
# claim that all legacy controllers are already independent of CEGUI.
if(TARGET pal4-ui-port-headers)
    return()
endif()
set(_pal4_ui_port_headers
    ui/game/text_window_snapshot.h
    ui/game/system_toolbar_operations.h
    ui/game/system_toolbar_visibility.h
    ui/game/system_toolbar_click_actions.h
    ui/game/native_system_menu_decorations.h
    core/inventory/native_smith_window_layout.h
    core/inventory/native_trade_window_layout.h
    ui/game/native_shop_selector_layout.h
    core/inventory/native_shop_selector_input.h
    core/scene/world_map_event_handlers.h
    core/scene/world_map_click.h
    core/scene/world_map_fly_start.h
    ui/game/select_dialog.h
    ui/game/native_quiz_presentation.h
    ui/game/pal_test_window_answer_input.h
    ui/game/native_cast_presentation.h
    ui/game/ui_object_panel_input.h
    ports/windows_rw/ui/native_movie_presentation.h
    ports/windows_rw/bink/native_movie_stream.h
    ui/game/native_picture_presentation.h
    ui/game/jigsaw_window_step.h
    ui/game/ui_property_grid.h
    core/characters/jump_hint_progress_bar.h
    ui/game/draw_overlay_view.h
    ui/game/control_page_view.h
    ui/game/dialog_assets.h
    ui/game/dialogue_view.h
    ui/game/introduction_view.h
    ui/game/inventory_view.h
    ui/game/menu_view.h
    ui/game/popup_menu_view.h
    ui/game/prompt_view.h
    ui/game/quantity_spinner.h
    ui/game/property_view.h
    ui/game/role_selector_view.h
    ui/game/role_state_view.h
    ui/game/slot_list_view.h
    ui/game/source_font_metrics.h
    ui/game/system_menu_view.h
    core/base/system_overlay_view.h
    ui/game/text_window_view.h
    ui/game/native_control_list_binding.h
    core/inventory/native_trade_window_repeat.h
    core/inventory/trade_window_confirmation.h
    core/combat/native_combat_main_frame.h
    core/combat/native_combat_main_session.h
    core/combat/native_combat_role_state_elements.h
    core/combat/native_combat_role_state_frame.h
    core/combat/native_combat_role_input.h
    ui/game/ui_keyboard_events.h
    core/combat/native_combat_ending_elements.h
    core/combat/native_combat_ending_window.h
    core/combat/native_combat_ending_presentation.h
    ui/game/ui_text_image_overlay.h
    ui/game/native_ui_presentation.h
    ui/game/native_help_window.h
    core/scene/native_scene_hud_help.h
    core/scene/native_scene_hud_skill.h
    ui/game/native_selector_navigation_layout.h)
list(REMOVE_DUPLICATES _pal4_ui_port_headers)
get_filename_component(_pal4_ui_port_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(_pal4_ui_port_sources)
foreach(_pal4_ui_port_header IN LISTS _pal4_ui_port_headers)
    if(NOT EXISTS "${_pal4_ui_port_root}/${_pal4_ui_port_header}")
        message(FATAL_ERROR "UI port contract header is missing: ${_pal4_ui_port_header}")
    endif()
    get_filename_component(_pal4_ui_port_name "${_pal4_ui_port_header}" NAME_WE)
    set(_pal4_ui_port_source "${CMAKE_CURRENT_BINARY_DIR}/ui-port-headers/${_pal4_ui_port_name}.cpp")
    file(GENERATE OUTPUT "${_pal4_ui_port_source}" CONTENT "#include \"${_pal4_ui_port_header}\"\n")
    list(APPEND _pal4_ui_port_sources "${_pal4_ui_port_source}")
endforeach()
add_library(pal4-ui-port-headers OBJECT ${_pal4_ui_port_sources})
target_include_directories(pal4-ui-port-headers PRIVATE "${_pal4_ui_port_root}")
target_compile_features(pal4-ui-port-headers PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(pal4-ui-port-headers PRIVATE /utf-8 /W4)
else()
    target_compile_options(pal4-ui-port-headers PRIVATE -Wall -Wextra -Werror)
endif()
unset(_pal4_ui_port_headers)
unset(_pal4_ui_port_sources)
unset(_pal4_ui_port_root)
