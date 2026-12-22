# Runs CMD (a ;-list ending with --out OUTPUT) and compares OUTPUT with GOLDEN.
# The race itself is the same build profile only (ADR-0009), so CMake adds
# this test on Linux, where the golden file was written. To refresh it after
# an intended change, run the command of the test (ctest -V shows it) with
# --out fixtures/presentation/oval_race.jsonl.
execute_process(COMMAND ${CMD} RESULT_VARIABLE run_result ERROR_VARIABLE errors)
if(NOT run_result EQUAL 0)
    message(FATAL_ERROR "race-cli present failed: ${run_result} ${errors}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUTPUT}" "${GOLDEN}" RESULT_VARIABLE compare_result)
if(NOT compare_result EQUAL 0)
    message(FATAL_ERROR "present output differs from ${GOLDEN}")
endif()
