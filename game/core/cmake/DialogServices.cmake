include_guard(GLOBAL)
get_filename_component(_pal4_dialog_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
add_library(pal4_dialog_services STATIC
    "${_pal4_dialog_root}/ui/game/dialog.cpp"
    "${_pal4_dialog_root}/ui/game/dialog_assets.cpp"
    "${_pal4_dialog_root}/ui/game/bitmap_font.cpp"
    "${_pal4_dialog_root}/ui/game/source_font_metrics.cpp"
    "${_pal4_dialog_root}/ui/game/dialog_text.cpp"
    "${_pal4_dialog_root}/ui/game/dialog_typewriter.cpp"
    "${_pal4_dialog_root}/ui/game/dialog_layout.cpp"
    "${_pal4_dialog_root}/ui/game/dialog_unicode.cpp"
    "${_pal4_dialog_root}/ui/game/prompt_view.cpp"
    "${_pal4_dialog_root}/ui/game/tutorial_assets.cpp"
    "${_pal4_dialog_root}/ui/game/hint_window_resize.cpp"
    "${_pal4_dialog_root}/ui/game/rich_text_layout.cpp"
    "${_pal4_dialog_root}/core/scripting/script_talk_handler.cpp"
    "${_pal4_dialog_root}/core/scripting/script_random_talk_show.cpp"
    "${_pal4_dialog_root}/core/scripting/script_scenario_portrait.cpp"
    "${_pal4_dialog_root}/core/scripting/scenario_dialog_portrait.cpp"
    "${_pal4_dialog_root}/core/scripting/scenario_dialog_layout.cpp"
    "${_pal4_dialog_root}/core/scripting/scenario_dialog_text_display.cpp")
target_include_directories(pal4_dialog_services PUBLIC
    "${_pal4_dialog_root}" "${_pal4_dialog_root}"
    PRIVATE "${_pal4_dialog_root}/third_party/tinyxml-2.5.3")
target_compile_definitions(pal4_dialog_services PRIVATE TIXML_USE_STL)
target_compile_features(pal4_dialog_services PUBLIC cxx_std_20)
set_target_properties(pal4_dialog_services PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(TARGET pal4_ui_xml)
    target_link_libraries(pal4_dialog_services PRIVATE pal4_ui_xml)
elseif(TARGET pal4_rmlui_sequence)
    target_link_libraries(pal4_dialog_services PRIVATE pal4_rmlui_sequence)
else()
    message(FATAL_ERROR "Dialog services require the existing TinyXML target")
endif()
if(MSVC)
    target_compile_options(pal4_dialog_services PRIVATE /utf-8 /W4 /WX)
else()
    target_compile_options(pal4_dialog_services PRIVATE -Wall -Wextra -Werror)
endif()
