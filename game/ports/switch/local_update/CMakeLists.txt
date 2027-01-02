cmake_minimum_required(VERSION 3.24)
project(pal4_local_update LANGUAGES CXX)
if(NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64" OR NOT IS_DIRECTORY "${PAL4_LOCAL_PAYLOAD}")
    message(FATAL_ERROR "Requires Switch toolchain and locally verified PAL4_LOCAL_PAYLOAD")
endif()
add_executable(pal4_local_update main.cpp)
set_target_properties(pal4_local_update PROPERTIES SUFFIX .elf)
target_compile_features(pal4_local_update PRIVATE cxx_std_20)
target_compile_options(pal4_local_update PRIVATE -O2 -Wall -Wextra -Werror)
target_include_directories(pal4_local_update SYSTEM PRIVATE "${DEVKITPRO}/libnx/include")
target_link_directories(pal4_local_update PRIVATE "${DEVKITPRO}/libnx/lib")
target_link_libraries(pal4_local_update PRIVATE nx)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/pal4_local_update.nacp"
    COMMAND "${DEVKITPRO}/tools/bin/nacptool" --create "PAL4 Local Update" "Local user data" "0.2.8" "${CMAKE_CURRENT_BINARY_DIR}/pal4_local_update.nacp" VERBATIM)
file(GLOB_RECURSE payload_files CONFIGURE_DEPENDS "${PAL4_LOCAL_PAYLOAD}/*")
set(switch_icon "${CMAKE_CURRENT_SOURCE_DIR}/../../../../assets/branding/openpal4.jpg")
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/pal4_local_update.nro"
    COMMAND "${DEVKITPRO}/tools/bin/elf2nro" "$<TARGET_FILE:pal4_local_update>" "${CMAKE_CURRENT_BINARY_DIR}/pal4_local_update.nro"
        "--nacp=${CMAKE_CURRENT_BINARY_DIR}/pal4_local_update.nacp" "--icon=${switch_icon}" "--romfsdir=${PAL4_LOCAL_PAYLOAD}"
    DEPENDS pal4_local_update ${payload_files} "${CMAKE_CURRENT_BINARY_DIR}/pal4_local_update.nacp" "${switch_icon}" VERBATIM)
add_custom_target(local_update_nro ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/pal4_local_update.nro")
