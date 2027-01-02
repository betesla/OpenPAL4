# Shared by the standalone Windows VK and Win32 RW builds.
enable_language(RC)
function(pal4_windows_icon target)
    set(dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    target_sources(${target} PRIVATE "${dir}/openpal4.rc")
    target_include_directories(${target} PRIVATE "$<$<COMPILE_LANGUAGE:RC>:${dir}>")
    set_property(SOURCE "${dir}/openpal4.rc" APPEND PROPERTY OBJECT_DEPENDS "${dir}/openpal4-source.ico")
endfunction()
