# Generate ohos_shaders.h with SPIR-V bytecode embedded as byte arrays.
execute_process(
    COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/gen_shaders_header.py"
            "${SHADER_DIR}" "${OUT}"
    RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "Failed to generate ${OUT}")
endif()
