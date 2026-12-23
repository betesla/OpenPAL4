# About-page metadata. A source archive may have neither Git nor a checkout.
string(TIMESTAMP PAL4_BUILD_DAY "%Y-%m-%d" UTC)
set(PAL4_BUILD_REV "unknown")
if(DEFINED ENV{GITHUB_SHA} AND "$ENV{GITHUB_SHA}" MATCHES "^[0-9a-fA-F]+$")
    string(SUBSTRING "$ENV{GITHUB_SHA}" 0 10 PAL4_BUILD_REV)
elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../.git")
    find_package(Git QUIET)
    if(GIT_FOUND)
        execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=10 HEAD
            WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.."
            OUTPUT_VARIABLE launcher_revision OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET RESULT_VARIABLE launcher_git_status TIMEOUT 5)
        if(launcher_git_status EQUAL 0 AND launcher_revision MATCHES "^[0-9a-fA-F]+$")
            set(PAL4_BUILD_REV "${launcher_revision}")
        endif()
    endif()
endif()

function(pal4_launcher_build_info target)
    target_compile_definitions(${target} PRIVATE
        PAL4_BUILD_DAY="${PAL4_BUILD_DAY}" PAL4_BUILD_REV="${PAL4_BUILD_REV}")
endfunction()
