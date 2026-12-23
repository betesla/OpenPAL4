cmake_minimum_required(VERSION 3.22)
project(openpal4_launcher LANGUAGES CXX)
include(CTest)
include(contracts.cmake)
if(BUILD_TESTING)
    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
    add_test(NAME launcher_generated_ui COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/ui/generate.py" --check)
    if(UNIX AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../tools/portable/android_crash_receiver.py")
        add_test(NAME launcher_crash_receiver COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_crash_receiver.py")
    endif()
endif()
