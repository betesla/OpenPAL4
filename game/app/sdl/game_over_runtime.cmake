function(pal4_add_sdl_game_over_runtime)
    if(TARGET pal4_sdl_game_over_runtime)
        return()
    endif()
    add_library(pal4_sdl_game_over_runtime STATIC
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/game_over_image.cpp")
    target_include_directories(pal4_sdl_game_over_runtime PUBLIC "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    target_compile_features(pal4_sdl_game_over_runtime PUBLIC cxx_std_20)
    target_link_libraries(pal4_sdl_game_over_runtime PUBLIC
        pal4_chapter_game_over_state pal4_portable_scene_data)
    set_target_properties(pal4_sdl_game_over_runtime PROPERTIES POSITION_INDEPENDENT_CODE ON)
endfunction()
