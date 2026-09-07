# kill_process.cmake — kills PROCESS_NAME if running, writes FLAG_FILE if it was running
# Variables: PROCESS_NAME, FLAG_FILE (path where to store the restart flag)

# Check if the process is currently running
execute_process(
    COMMAND tasklist /FI "IMAGENAME eq ${PROCESS_NAME}" /FO CSV /NH
    OUTPUT_VARIABLE tasklist_output
    ERROR_QUIET
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

if(tasklist_output MATCHES "${PROCESS_NAME}")
    message(STATUS "kill_process: ${PROCESS_NAME} is running — killing and setting restart flag")
    # Write restart flag before killing
    file(WRITE "${FLAG_FILE}" "restart")
    execute_process(
        COMMAND taskkill /F /IM "${PROCESS_NAME}" /T
        RESULT_VARIABLE result
        OUTPUT_QUIET
        ERROR_QUIET
    )
    if(result AND NOT result EQUAL 128)
        message(STATUS "kill_process: taskkill returned ${result} (may be normal)")
    endif()
else()
    message(STATUS "kill_process: ${PROCESS_NAME} not running — no restart needed")
    # Clear any stale flag from a previous interrupted build
    if(EXISTS "${FLAG_FILE}")
        file(REMOVE "${FLAG_FILE}")
    endif()
endif()
