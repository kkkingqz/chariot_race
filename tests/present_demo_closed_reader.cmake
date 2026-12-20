# race-cli writes into a pipe whose reader stops after the first line.
# The host must neither die from SIGPIPE nor report a failure: a closed
# reader stops the showing, not the race (ADR-0005, ADR-0006).
execute_process(
    COMMAND "${RACE_CLI}" present-demo --pace 50
    COMMAND head -n 1
    RESULTS_VARIABLE results
    OUTPUT_VARIABLE first_line
    ERROR_VARIABLE errors)
list(GET results 0 cli_result)
if(NOT cli_result EQUAL 0)
    message(FATAL_ERROR "race-cli failed after the reader closed: ${cli_result} ${errors}")
endif()
if(NOT first_line MATCHES "^\\{\"kind\":\"begin\"")
    message(FATAL_ERROR "unexpected first line: ${first_line}")
endif()
if(NOT errors MATCHES "write_failed")
    message(FATAL_ERROR "expected a write_failed note on stderr, got: ${errors}")
endif()
