# The public SDK triangle macro is compiled unchanged. Tree iteration is a
# separate, explicitly authorized compatibility boundary.
get_filename_component(pal4_rw_collision_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
get_filename_component(pal4_rw_collision_repo "${pal4_rw_collision_root}/../.." ABSOLUTE)
set(PAL4_RW_COLLISION_SDK_INCLUDE "${pal4_rw_collision_repo}/refcode/renderwareGraphics/Graphics/rwsdk/include/null"
    CACHE PATH "Local RenderWare SDK directory containing the validated rtintsec.h")
if(NOT EXISTS "${PAL4_RW_COLLISION_SDK_INCLUDE}/rtintsec.h")
    message(FATAL_ERROR "Set PAL4_RW_COLLISION_SDK_INCLUDE to the local RenderWare SDK directory containing rtintsec.h")
endif()
file(SHA256 "${PAL4_RW_COLLISION_SDK_INCLUDE}/rtintsec.h" pal4_rw_collision_header_hash)
if(NOT pal4_rw_collision_header_hash STREQUAL "574ffa7de715ad7132bea090249506f897551ec86f390744fca8b24a887c852f")
    message(FATAL_ERROR "The public SDK intersection header differs from the validated input")
endif()
add_library(pal4_rw_collision_compat STATIC "${pal4_rw_collision_root}/scene/rw_collision_compat.cpp")
add_library(pal4_rw_box_compat STATIC "${pal4_rw_collision_root}/scene/rw_box_compat.cpp" "${pal4_rw_collision_root}/scene/rw_box_triangle.cpp")
target_include_directories(pal4_rw_box_compat PUBLIC "${pal4_rw_collision_root}/..")
target_link_libraries(pal4_rw_box_compat PUBLIC pal4_rw_collision_compat PRIVATE pal4_rw_math_compat)
target_compile_features(pal4_rw_box_compat PUBLIC cxx_std_20)
set_target_properties(pal4_rw_box_compat PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(pal4_rw_box_compat PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/fp:strict>
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Werror;-fno-fast-math;-ffp-contract=off>)
add_executable(pal4_rw_box_compat_contract EXCLUDE_FROM_ALL "${pal4_rw_collision_root}/../tests/scene/rw_box_compat_tests.cpp")
target_link_libraries(pal4_rw_box_compat_contract PRIVATE pal4_rw_box_compat)
target_include_directories(pal4_rw_collision_compat PUBLIC "${pal4_rw_collision_root}/..")
target_compile_features(pal4_rw_collision_compat PUBLIC cxx_std_20)
set_target_properties(pal4_rw_collision_compat PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(pal4_rw_collision_compat PRIVATE /fp:strict)
else()
    target_compile_options(pal4_rw_collision_compat PRIVATE -fno-fast-math -ffp-contract=off)
endif()
add_executable(pal4_rw_collision_compat_contract EXCLUDE_FROM_ALL
    "${pal4_rw_collision_root}/../tests/scene/rw_collision_compat_tests.cpp")
target_link_libraries(pal4_rw_collision_compat_contract PRIVATE pal4_rw_collision_compat)
add_executable(pal4_rw_collision_triangle_contract EXCLUDE_FROM_ALL
    "${pal4_rw_collision_root}/../tests/scene/rw_collision_triangle_tests.cpp")
target_link_libraries(pal4_rw_collision_triangle_contract PRIVATE pal4_rw_collision_triangle)
add_library(pal4_rw_collision_triangle STATIC "${pal4_rw_collision_root}/scene/rw_collision_triangle.cpp")
target_include_directories(pal4_rw_collision_triangle PUBLIC "${pal4_rw_collision_root}/.."
    PRIVATE "${PAL4_RW_COLLISION_SDK_INCLUDE}")
target_compile_features(pal4_rw_collision_triangle PUBLIC cxx_std_20)
set_target_properties(pal4_rw_collision_triangle PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    # This adapter consumes only the SDK's scalar triangle macro. Suppress the
    # unrelated x86-only inline conversion helpers when parsing it on Win64.
    target_compile_definitions(pal4_rw_collision_triangle PRIVATE NOASM RWINT32FROMFLOAT)
endif()
if(MSVC)
    target_compile_options(pal4_rw_collision_triangle PRIVATE /fp:strict)
else()
    target_compile_options(pal4_rw_collision_triangle PRIVATE -fno-fast-math -ffp-contract=off)
endif()
