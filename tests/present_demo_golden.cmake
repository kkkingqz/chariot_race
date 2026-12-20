# Runs race-cli present-demo and compares its output with the golden stream.
# To refresh the golden file after an intended change:
#   race-cli present-demo --out fixtures/presentation/scripted_demo.jsonl
execute_process(COMMAND "${RACE_CLI}" present-demo --out "${OUTPUT}" RESULT_VARIABLE run_result)
if(NOT run_result EQUAL 0)
    message(FATAL_ERROR "race-cli present-demo failed: ${run_result}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUTPUT}" "${GOLDEN}" RESULT_VARIABLE compare_result)
if(NOT compare_result EQUAL 0)
    message(FATAL_ERROR "present-demo output differs from ${GOLDEN}")
endif()
