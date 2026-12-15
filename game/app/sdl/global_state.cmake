# One settings/config owner for all SDL application entry points.
function(pal4_add_sdl_global_state sdl_target)
    if(TARGET pal4_sdl_global_state)
        return()
    endif()
    set(global_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    add_library(pal4_sdl_global_state STATIC
        "${global_dir}/sdl_global_state.cpp"
        "${global_dir}/game_config_runtime.cpp")
    target_include_directories(pal4_sdl_global_state PUBLIC "${global_dir}")
    target_link_libraries(pal4_sdl_global_state PUBLIC
        pal4_chapter_global_state pal4_portable_chapter_host "${sdl_target}")
endfunction()
