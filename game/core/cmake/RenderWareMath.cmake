# Limited numeric compatibility authorized by the user on 2026-11-05.
# Keep this boundary independent of game algorithms and native Win32 SDK links.
if(TARGET pal4_rw_math_compat)
    return()
endif()
get_filename_component(pal4_rw_math_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
add_library(pal4_rw_scalar_compat STATIC "${pal4_rw_math_root}/compat/rw_scalar_compat.cpp")
# Scalar compatibility exports the forwarding header and its shared PC24
# dependency to math, collision, librw and standalone arithmetic consumers.
target_include_directories(pal4_rw_scalar_compat PUBLIC
    "${pal4_rw_math_root}/.." "${pal4_rw_math_root}/..")
target_compile_features(pal4_rw_scalar_compat PUBLIC cxx_std_20)
set_target_properties(pal4_rw_scalar_compat PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(pal4_rw_scalar_compat PRIVATE /fp:strict)
else()
    target_compile_options(pal4_rw_scalar_compat PRIVATE -fno-fast-math -ffp-contract=off)
endif()
add_library(pal4_rw_math_compat STATIC "${pal4_rw_math_root}/compat/rw_math_compat.cpp")
target_link_libraries(pal4_rw_math_compat PUBLIC pal4_rw_scalar_compat)
target_include_directories(pal4_rw_math_compat PUBLIC "${pal4_rw_math_root}/..")
target_compile_features(pal4_rw_math_compat PUBLIC cxx_std_20)
set_target_properties(pal4_rw_math_compat PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(pal4_rw_math_compat PRIVATE /fp:strict)
else()
    target_compile_options(pal4_rw_math_compat PRIVATE -fno-fast-math -ffp-contract=off)
endif()
# SDK-derived inputs are supplied explicitly; no game assets enter the binary.
add_executable(pal4_rw_math_compat_contract EXCLUDE_FROM_ALL
    "${pal4_rw_math_root}/../tests/core/rw_math_compat_tests.cpp")
target_link_libraries(pal4_rw_math_compat_contract PRIVATE pal4_rw_math_compat)
