# kill_process.cmake — closes PROCESS_NAME if running (WM_CLOSE, never a forced kill), writes FLAG_FILE if it was running
# Variables: PROCESS_NAME, FLAG_FILE (path where to store the restart flag)
# A forced kill would skip the cleanup of the application (e.g. the restore of the system combo box animation).

function(is_running out)
    execute_process(
        COMMAND tasklist /FI "IMAGENAME eq ${PROCESS_NAME}" /FO CSV /NH
        OUTPUT_VARIABLE tasklist_output
        ERROR_QUIET
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    if(tasklist_output MATCHES "${PROCESS_NAME}")
        set(${out} TRUE PARENT_SCOPE)
    else()
        set(${out} FALSE PARENT_SCOPE)
    endif()
endfunction()

is_running(running)
if(running)
    message(STATUS "kill_process: ${PROCESS_NAME} is running — sending WM_CLOSE and setting restart flag")
    # Write restart flag before closing
    file(WRITE "${FLAG_FILE}" "restart")
    # without /F, taskkill posts WM_CLOSE to the windows of the process
    execute_process(
        COMMAND taskkill /IM "${PROCESS_NAME}"
        OUTPUT_QUIET
        ERROR_QUIET
    )
    foreach(i RANGE 1 30) # up to about 15 s for the application to save its settings and exit
        is_running(running)
        if(NOT running)
            break()
        endif()
        execute_process(COMMAND ${CMAKE_COMMAND} -E sleep 0.5)
    endforeach()
    if(running)
        file(REMOVE "${FLAG_FILE}")
        message(FATAL_ERROR "kill_process: ${PROCESS_NAME} did not close after WM_CLOSE (a dialog may be open); close it and build again")
    endif()
else()
    message(STATUS "kill_process: ${PROCESS_NAME} not running — no restart needed")
    # Clear any stale flag from a previous interrupted build
    if(EXISTS "${FLAG_FILE}")
        file(REMOVE "${FLAG_FILE}")
    endif()
endif()
