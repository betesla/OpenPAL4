# Keep the NRO and installed application's NACP recording policy identical.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(_PAL4_CAPTURE_METADATA_TOOL "${CMAKE_CURRENT_LIST_DIR}/switch_capture_metadata.py")
function(pal4_create_capture_nacp output title author version)
    add_custom_command(OUTPUT "${output}"
        COMMAND "${DEVKITPRO}/tools/bin/nacptool" --create "${title}" "${author}" "${version}" "${output}"
        COMMAND "${Python3_EXECUTABLE}" "${_PAL4_CAPTURE_METADATA_TOOL}" enable "${output}"
        DEPENDS "${_PAL4_CAPTURE_METADATA_TOOL}" VERBATIM)
endfunction()
