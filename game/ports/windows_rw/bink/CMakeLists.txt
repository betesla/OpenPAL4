if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Original Bink runtime requires MSVC Win32 (-A Win32).")
endif()

get_filename_component(_fresh "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
add_library(pal4_bink_native STATIC
    native_bink_decoder.cpp)
target_compile_features(pal4_bink_native PUBLIC cxx_std_20)
target_include_directories(pal4_bink_native PUBLIC "${_fresh}")

add_library(pal4_miles_native STATIC native_miles_digital_driver.cpp
    native_miles_3d_listener.cpp "${_fresh}/media/audio/audio_provider_search.cpp")
target_compile_features(pal4_miles_native PUBLIC cxx_std_20)
target_include_directories(pal4_miles_native PUBLIC "${_fresh}")

add_library(pal4_miles_sound_native STATIC
    native_miles_sound_2d_runtime.cpp native_ui_sound_playback.cpp
    native_dialog_voice_playback.cpp
    native_miles_sound_3d_runtime.cpp
    "${_fresh}/media/audio/audio_3d_sample.cpp"
    "${_fresh}/media/audio/audio_3d_sample_play.cpp"
    "${_fresh}/media/audio/audio_3d_sample_control.cpp"
    "${_fresh}/media/audio/audio_playback_handle.cpp")
target_compile_features(pal4_miles_sound_native PUBLIC cxx_std_20)
target_include_directories(pal4_miles_sound_native PUBLIC "${_fresh}")
if(TARGET pal4_portable_sound AND TARGET pal4_portable_package)
    set(_rw_sound_reader pal4_portable_sound pal4_portable_package)
else()
    if(NOT CMAKE_C_COMPILER_LOADED)
        enable_language(C)
    endif()
    add_library(pal4_rw_sound_reader STATIC
        "${_fresh}/media/audio/sound_asset.cpp"
        "${_fresh}/media/audio/music_asset.cpp"
        "${_fresh}/core/resources/package.cpp"
        "${_fresh}/core/resources/package_archive.cpp"
        "${_fresh}/core/resources/package_archive_index.cpp"
        "${_fresh}/core/resources/package_name_crc.cpp"
        "${_fresh}/core/resources/package_tea.cpp"
        "${_fresh}/third_party/minilzo-2.09/minilzo.c")
    target_include_directories(pal4_rw_sound_reader PRIVATE "${_fresh}" "${_fresh}/third_party/minilzo-2.09")
    target_compile_features(pal4_rw_sound_reader PUBLIC cxx_std_20)
    set(_rw_sound_reader pal4_rw_sound_reader)
endif()
target_link_libraries(pal4_miles_sound_native PUBLIC pal4_miles_native ${_rw_sound_reader})

add_library(pal4_miles_music_native STATIC
    native_miles_music_stream.cpp
    native_background_music_runtime.cpp
    native_script_music_runtime.cpp
    "${_fresh}/media/audio/audio_stream.cpp"
    "${_fresh}/media/audio/audio_stream_open.cpp"
    "${_fresh}/media/audio/audio_stream_update.cpp")
target_compile_features(pal4_miles_music_native PUBLIC cxx_std_20)
target_include_directories(pal4_miles_music_native PUBLIC "${_fresh}")
target_link_libraries(pal4_miles_music_native PUBLIC
    pal4_miles_native pal4_package_native ${_rw_sound_reader} winmm)

add_library(pal4_bink_package_native STATIC
    native_bink_package_source.cpp native_movie_stream.cpp)
target_compile_features(pal4_bink_package_native PUBLIC cxx_std_20)
target_include_directories(pal4_bink_package_native PUBLIC "${_fresh}")
target_link_libraries(pal4_bink_package_native PUBLIC
    pal4_bink_native pal4_package_native)
