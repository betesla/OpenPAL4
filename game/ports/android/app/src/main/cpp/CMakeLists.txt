cmake_minimum_required(VERSION 3.26)
project(pal4_android LANGUAGES C CXX)
include("${CMAKE_CURRENT_SOURCE_DIR}/vulkan_backend.cmake")

# Start and import without loading the SDL/Vulkan game or its media libraries.
set(launcher_core "${PORTS_ROOT}/../core/launcher")
add_library(pal4_launcher SHARED launcher_flow_jni.cpp launcher_data_jni.cpp launcher_update_jni.cpp
    "${launcher_core}/data_import.cpp" "${launcher_core}/update_manifest.cpp")
target_compile_features(pal4_launcher PRIVATE cxx_std_20)
target_include_directories(pal4_launcher PRIVATE "${PORTS_ROOT}/..")
target_link_options(pal4_launcher PRIVATE "-Wl,-z,max-page-size=16384" "-Wl,--exclude-libs,ALL")
