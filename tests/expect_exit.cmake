# Runs CMD (a ;-list) and fails unless its exit code equals EXPECTED.
execute_process(COMMAND ${CMD} RESULT_VARIABLE code OUTPUT_QUIET ERROR_QUIET)
if(NOT code EQUAL EXPECTED)
    message(FATAL_ERROR "exit code ${code}, expected ${EXPECTED}: ${CMD}")
endif()
