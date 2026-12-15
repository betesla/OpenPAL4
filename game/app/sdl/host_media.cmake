# Shared native media composition for Linux validation tools.
function(pal4_add_host_sdl_media)
    if(TARGET pal4_host_sdl_media)
        return()
    endif()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PAL4_HOST_MEDIA REQUIRED IMPORTED_TARGET sdl2 mpv)
    set(PAL4_MAZE_SDL_MIXER_PREFIX "" CACHE PATH "Optional host mixer installation with actual MPG123 timing")
    set(media_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    add_library(pal4_host_sdl_media STATIC
        "${media_root}/media.cpp" "${media_root}/../../media/video/movie_stream.cpp" "${media_root}/../../media/video/mpv_movie_player.cpp"
        "${media_root}/../../media/audio/audio.cpp" "${media_root}/../../media/audio/music_stream.cpp")
    target_compile_features(pal4_host_sdl_media PUBLIC cxx_std_20)
    target_link_libraries(pal4_host_sdl_media PUBLIC
        PkgConfig::PAL4_HOST_MEDIA pal4_audio_stream_core pal4_portable_chapter_host)
    if(PAL4_MAZE_SDL_MIXER_PREFIX)
        if(NOT EXISTS "${PAL4_MAZE_SDL_MIXER_PREFIX}/lib/libSDL2_mixer.a")
            message(FATAL_ERROR "PAL4_MAZE_SDL_MIXER_PREFIX must contain the host static mixer")
        endif()
        pkg_check_modules(PAL4_HOST_MPG123 REQUIRED IMPORTED_TARGET libmpg123)
        target_link_libraries(pal4_host_sdl_media PRIVATE
            "${PAL4_MAZE_SDL_MIXER_PREFIX}/lib/libSDL2_mixer.a" PkgConfig::PAL4_HOST_MPG123)
        target_include_directories(pal4_host_sdl_media SYSTEM BEFORE PRIVATE
            "${PAL4_MAZE_SDL_MIXER_PREFIX}/include/SDL2")
        target_compile_definitions(pal4_host_sdl_media PRIVATE PAL4_SDL_MIXER_EXPECT_POSITION)
    else()
        pkg_check_modules(PAL4_HOST_MIXER REQUIRED IMPORTED_TARGET SDL2_mixer)
        target_link_libraries(pal4_host_sdl_media PRIVATE PkgConfig::PAL4_HOST_MIXER)
    endif()
endfunction()
