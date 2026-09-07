# restart_process.cmake — restarts EXE_PATH if FLAG_FILE exists (set by kill_process.cmake)
# Variables: EXE_PATH (full path to exe), FLAG_FILE (same path used by kill_process.cmake)

if(EXISTS "${FLAG_FILE}")
    file(REMOVE "${FLAG_FILE}")
    message(STATUS "restart_process: restarting ${EXE_PATH}")
    # Launch detached via "start" so cmake does not wait for the process to exit
    execute_process(
        COMMAND cmd.exe /c start "" "${EXE_PATH}"
        RESULT_VARIABLE result
        OUTPUT_QUIET
        ERROR_QUIET
    )
    if(result)
        message(STATUS "restart_process: start returned ${result} (non-fatal)")
    endif()
else()
    message(STATUS "restart_process: no restart flag — process was not running before build")
endif()
