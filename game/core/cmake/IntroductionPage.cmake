include_guard(GLOBAL)
get_filename_component(_pal4_introduction_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
add_library(pal4_introduction_model STATIC
    "${_pal4_introduction_root}/ui/game/introduction_page.cpp"
    "${_pal4_introduction_root}/ui/game/introduction_window_panel_events.cpp"
    "${_pal4_introduction_root}/ui/game/introduction_window_visibility.cpp")
target_include_directories(pal4_introduction_model PUBLIC
    "${_pal4_introduction_root}" "${_pal4_introduction_root}")
target_compile_features(pal4_introduction_model PUBLIC cxx_std_20)
set_target_properties(pal4_introduction_model PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(pal4_introduction_model PRIVATE /utf-8 /W4 /WX)
else()
    target_compile_options(pal4_introduction_model PRIVATE -Wall -Wextra -Werror)
endif()
