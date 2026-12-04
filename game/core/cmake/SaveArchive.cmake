include_guard(GLOBAL)
get_filename_component(_pal4_save_archive_root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
# One text/archive implementation, shared by native metadata and portable saves.
add_library(pal4_archive_stream STATIC
    "${_pal4_save_archive_root}/core/resources/archive_stream_adapter.cpp"
    "${_pal4_save_archive_root}/core/resources/archive_text_reader.cpp"
    "${_pal4_save_archive_root}/core/resources/archive_text_writer.cpp")
add_library(pal4_binary_xml STATIC
    "${_pal4_save_archive_root}/core/resources/binary_xml_config.cpp"
    "${_pal4_save_archive_root}/core/saves/binary_xml_memory.cpp"
    "${_pal4_save_archive_root}/core/resources/xml_attribute_record.cpp")
add_library(pal4_save_archive STATIC
    "${_pal4_save_archive_root}/core/saves/native_game_save_archive_reader.cpp"
    "${_pal4_save_archive_root}/core/saves/native_game_save_archive_buffer.cpp"
    "${_pal4_save_archive_root}/core/saves/game_save_summary_native.cpp"
    "${_pal4_save_archive_root}/core/saves/native_arena_cache_save_section.cpp")
target_link_libraries(pal4_save_archive PUBLIC pal4_archive_stream pal4_binary_xml)
foreach(_target IN ITEMS pal4_archive_stream pal4_binary_xml pal4_save_archive)
    target_include_directories(${_target} PUBLIC "${_pal4_save_archive_root}" "${_pal4_save_archive_root}")
    target_compile_features(${_target} PUBLIC cxx_std_20)
    set_target_properties(${_target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(MSVC)
        target_compile_options(${_target} PRIVATE /utf-8 /W4)
    endif()
endforeach()
