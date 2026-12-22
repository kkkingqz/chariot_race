# race-cli writes into a pipe whose reader stops after the first line.
# The host must neither die from SIGPIPE nor report a failure: a closed
# reader stops the showing, not the race (ADR-0005, ADR-0006).
# At --pace 5 the whole demo takes about 10.7 s; once the reader is gone the
# host must stop waiting between snapshots, so it ends within a second or two.
string(TIMESTAMP started "%s" UTC)
execute_process(
    COMMAND "${RACE_CLI}" present-demo --pace 5
    COMMAND head -n 1
    RESULTS_VARIABLE results
    OUTPUT_VARIABLE first_line
    ERROR_VARIABLE errors)
string(TIMESTAMP finished "%s" UTC)
math(EXPR seconds "${finished} - ${started}")
# Whole seconds only: allow 6 of the 10.7 s a waiting host would need.
if(seconds GREATER 6)
    message(FATAL_ERROR "race-cli kept waiting after the reader closed: ${seconds} s")
endif()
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
