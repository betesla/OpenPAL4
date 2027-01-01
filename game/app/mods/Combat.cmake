# The VK player is MSVC, while QuickJS and wasm3 use a GCC-compatible C
# toolchain. Only the engine provides this adapter. No native code in a MOD.
option(PAL4_MOD_COMBAT "Route physical attacks exclusively through the portable MOD host" OFF)
if(PAL4_MOD_COMBAT)
    add_compile_definitions(PAL4_MOD_COMBAT=1)
    set(PAL4_MOD_DEPS "" CACHE PATH "Directory populated by tools/mods/prepare.py")
    if(NOT EXISTS "${PAL4_MOD_DEPS}/nlohmann/json.hpp")
        message(FATAL_ERROR "Set PAL4_MOD_DEPS to the prepared host dependencies")
    endif()
    if(WIN32)
        set(PAL4_COMBAT_HOST_FILE "" CACHE FILEPATH "Matching engine pal4_combat_host.dll (not a MOD)")
        if(PAL4_COMBAT_HOST_FILE)
            add_custom_target(pal4_stage_combat_host
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${PAL4_COMBAT_HOST_FILE}"
                    "${CMAKE_BINARY_DIR}/pal4_combat_host.dll"
                DEPENDS "${PAL4_COMBAT_HOST_FILE}" VERBATIM)
        endif()
    endif()
endif()
