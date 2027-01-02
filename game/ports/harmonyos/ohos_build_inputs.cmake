# Inputs shared by the native entry point and the Vulkan subdirectory.
set(PAL4_OHOS_EMBEDDED_SPV
    atomic_basic.vert.spv atomic_basic.frag.spv
    combat_oldtv.frag.spv scene_blur.frag.spv scene_invert.frag.spv)
set(PAL4_OHOS_SNAPSHOT_FILES
    ohos_shaders.h ${PAL4_OHOS_EMBEDDED_SPV}
    shadow_texture_spirv.inc atomic_skin_spirv.inc atomic_particle_spirv.inc
    water_reflection.comp.spv)

function(pal4_ohos_resolve_shaders mode directory result)
    string(TOUPPER "${mode}" mode)
    if(NOT mode MATCHES "^(AUTO|ON|OFF)$")
        message(FATAL_ERROR "PAL4_OHOS_REGENERATE_SHADERS must be AUTO, ON or OFF; got '${mode}'")
    endif()
    set(missing "")
    foreach(name IN LISTS PAL4_OHOS_SNAPSHOT_FILES)
        if(NOT EXISTS "${directory}/${name}" OR IS_DIRECTORY "${directory}/${name}")
            list(APPEND missing "${name}")
        endif()
    endforeach()
    if(mode STREQUAL "OFF" AND missing)
        list(JOIN missing ", " details)
        message(FATAL_ERROR "Incomplete HarmonyOS shader snapshot in ${directory}: ${details}. "
            "Supply all files or use -DPAL4_OHOS_REGENERATE_SHADERS=AUTO with glslc and Python 3.")
    endif()
    if(mode STREQUAL "ON" OR missing)
        set(${result} ON PARENT_SCOPE)
    else()
        set(${result} OFF PARENT_SCOPE)
    endif()
endfunction()

# Never mix headers from one SDK with the shared object from another.
function(pal4_ohos_resolve_mixer result)
    foreach(prefix IN LISTS ARGN)
        if(EXISTS "${prefix}/lib/libSDL2_mixer-2.0.so.0" AND
           EXISTS "${prefix}/include/SDL2/SDL_mixer.h")
            set(${result} "${prefix}" PARENT_SCOPE)
            return()
        endif()
    endforeach()
    message(FATAL_ERROR "Missing HarmonyOS SDL2_mixer: expected lib/libSDL2_mixer-2.0.so.0 "
        "and include/SDL2/SDL_mixer.h under one prefix. Checked: ${ARGN}. "
        "Set -DPAL4_OHOS_MIXER_ROOT=<prefix> to select a separate SDK.")
endfunction()
