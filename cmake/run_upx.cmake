# run_upx.cmake — runs UPX on TARGET_FILE, ignores failure (non-fatal for incremental builds)
execute_process(
    COMMAND "${UPX_EXECUTABLE}" "${TARGET_FILE}"
    RESULT_VARIABLE upx_result
)
if(upx_result)
    message(STATUS "UPX: compression failed or file already compressed (non-fatal, code ${upx_result})")
else()
    message(STATUS "UPX: compressed ${TARGET_FILE}")
endif()
