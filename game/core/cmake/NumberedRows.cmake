include_guard(GLOBAL)
get_filename_component(_pal4_row_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
add_library(pal4_numbered_rows STATIC
    "${_pal4_row_root}/ui/game/numbered_row_render.cpp"
    "${_pal4_row_root}/core/base/time_formatter.cpp")
target_include_directories(pal4_numbered_rows PUBLIC "${_pal4_row_root}")
target_compile_features(pal4_numbered_rows PUBLIC cxx_std_20)
set_target_properties(pal4_numbered_rows PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(pal4_numbered_rows PRIVATE /utf-8 /W4 /WX)
else()
    target_compile_options(pal4_numbered_rows PRIVATE -Wall -Wextra -Werror)
endif()
