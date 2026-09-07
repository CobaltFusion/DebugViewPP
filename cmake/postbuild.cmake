# postbuild.cmake — copies exe to -small, runs UPX, all non-fatal
# Variables: SOURCE_EXE, TARGET_SMALL, UPX_EXECUTABLE

# Copy (non-fatal — target may be locked if user has it open)
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E copy "${SOURCE_EXE}" "${TARGET_SMALL}"
    RESULT_VARIABLE copy_result
    ERROR_QUIET
)
if(copy_result)
    message(STATUS "postbuild: copy to ${TARGET_SMALL} failed (code ${copy_result}) — file may be locked")
else()
    message(STATUS "postbuild: copied ${SOURCE_EXE} → ${TARGET_SMALL}")
endif()

# UPX compression (non-fatal)
if(NOT copy_result)
    execute_process(
        COMMAND "${UPX_EXECUTABLE}" "${TARGET_SMALL}"
        RESULT_VARIABLE upx_result
        OUTPUT_QUIET
        ERROR_QUIET
    )
    if(upx_result)
        message(STATUS "postbuild: UPX failed or already compressed (code ${upx_result})")
    else()
        message(STATUS "postbuild: UPX compressed ${TARGET_SMALL}")
    endif()
endif()
