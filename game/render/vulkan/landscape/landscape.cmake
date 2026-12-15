# Same SceneWorldRenderer and active Vulkan pass as the classic world path.
set(_land "${CMAKE_CURRENT_LIST_DIR}")
foreach(_stage vert frag composite probes)
    if(_stage STREQUAL composite OR _stage STREQUAL probes)
        set(_input "${_land}/${_stage}.frag")
    else()
        set(_input "${_land}/landscape.${_stage}")
    endif()
    set(_code "${CMAKE_CURRENT_BINARY_DIR}/landscape_${_stage}.inc")
    add_custom_command(OUTPUT "${_code}"
        COMMAND ${pal4_shader_compiler} ${pal4_shader_include} -O
                -o "${_code}" "${_input}"
        DEPENDS "${_input}" "${_land}/frame.glsl" "${_land}/sun.glsl" "${_land}/resolve.glsl" "${_land}/aerial.glsl"
                "${_land}/indirect.glsl" "${_land}/shadows.glsl" "${_land}/creek.glsl" "${_land}/daylight.glsl" VERBATIM)
    set_source_files_properties("${_code}" PROPERTIES HEADER_FILE_ONLY TRUE)
    target_sources(pal4_vulkan_scene PRIVATE "${_code}")
endforeach()
target_sources(pal4_vulkan_scene PRIVATE
    "${_land}/renderer.cpp" "${_land}/upload.cpp" "${_land}/pipeline.cpp" "${_land}/package.cpp")
target_compile_definitions(pal4_vulkan_scene PRIVATE PAL4_VULKAN_LANDSCAPE=1)
if(MSVC)
    target_compile_options(pal4_vulkan_scene PRIVATE /utf-8)
endif()
target_include_directories(pal4_vulkan_scene PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
if(BUILD_TESTING)
    add_executable(pal4-landscape-package-test EXCLUDE_FROM_ALL
        "${_land}/../../../tests/vulkan/landscape_package_test.cpp" "${_land}/package.cpp")
    target_include_directories(pal4-landscape-package-test PRIVATE "${_land}/.." "${_land}/../../..")
    target_compile_features(pal4-landscape-package-test PRIVATE cxx_std_20)
    add_test(NAME pal4_landscape_package COMMAND pal4-landscape-package-test)
endif()
