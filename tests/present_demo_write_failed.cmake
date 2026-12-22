# A failed write that is not a reader leaving must fail the host and say
# why: --out to a full device, and stdout redirected to it (not a pipe).
foreach(mode IN ITEMS out stdout)
    if(mode STREQUAL "out")
        execute_process(
            COMMAND "${RACE_CLI}" present-demo --out /dev/full
            RESULT_VARIABLE result
            ERROR_VARIABLE errors)
    else()
        execute_process(
            COMMAND "${RACE_CLI}" present-demo
            OUTPUT_FILE /dev/full
            RESULT_VARIABLE result
            ERROR_VARIABLE errors)
    endif()
    if(NOT result EQUAL 1)
        message(FATAL_ERROR "${mode}: expected exit code 1, got ${result}: ${errors}")
    endif()
    if(NOT errors MATCHES "write_failed")
        message(FATAL_ERROR "${mode}: expected write_failed on stderr, got: ${errors}")
    endif()
endforeach()
