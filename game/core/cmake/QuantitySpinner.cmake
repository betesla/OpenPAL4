if(TARGET pal4_portable_quantity_spinner)
    return()
endif()
get_filename_component(_pal4_quantity_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
add_library(pal4_portable_quantity_spinner STATIC
    "${_pal4_quantity_root}/../ui/game/quantity_spinner.cpp")
target_include_directories(pal4_portable_quantity_spinner PUBLIC
    "${_pal4_quantity_root}/.." "${_pal4_quantity_root}/..")
target_compile_features(pal4_portable_quantity_spinner PUBLIC cxx_std_20)
set_target_properties(pal4_portable_quantity_spinner PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(pal4_portable_quantity_spinner PRIVATE /utf-8 /W4)
else()
    target_compile_options(pal4_portable_quantity_spinner PRIVATE -Wall -Wextra -Werror)
endif()
if(BUILD_TESTING)
    add_executable(pal4-quantity-spinner-tests
        "${_pal4_quantity_root}/../tests/ui/quantity_spinner_tests.cpp")
    target_link_libraries(pal4-quantity-spinner-tests PRIVATE pal4_portable_quantity_spinner)
    add_test(NAME pal4-quantity-spinner COMMAND pal4-quantity-spinner-tests)
    # The unchanged offset-adapter suite guards the extraction's legacy
    # operation ordering, missing controls, integer wrap and callback behavior.
    add_executable(pal4-legacy-numeric-spinner-tests
        "${_pal4_quantity_root}/../tests/core/numeric_spinner_tests.cpp"
        "${_pal4_quantity_root}/../ui/game/numeric_spinner.cpp"
        "${_pal4_quantity_root}/../ui/game/numeric_spinner_controls.cpp")
    target_include_directories(pal4-legacy-numeric-spinner-tests PRIVATE
        "${_pal4_quantity_root}/..")
    target_compile_features(pal4-legacy-numeric-spinner-tests PRIVATE cxx_std_20)
    add_test(NAME pal4-legacy-numeric-spinner COMMAND pal4-legacy-numeric-spinner-tests)
endif()
