# Runs a race in full, then runs it again up to STOP, writes a checkpoint,
# resumes from it (race-cli resume) and requires the same outcome.
# Also records the full run (--record) and replays the record (race-cli replay),
# which must match the recorded digest.
# Arguments: CLI, INPUT, RULES, COMMANDS, STOP, WORK.
function(run_cli)
    execute_process(COMMAND ${CLI} ${ARGN} OUTPUT_QUIET RESULT_VARIABLE code)
    if(NOT code EQUAL 0)
        string(REPLACE ";" " " shown "${ARGN}")
        message(FATAL_ERROR "race-cli ${shown} exited with ${code}")
    endif()
endfunction()
run_cli(run ${INPUT} --rules ${RULES} --policy utility --commands ${COMMANDS}
        --out ${WORK}/p6_full.json --record ${WORK}/p6_record.json)
run_cli(run ${INPUT} --rules ${RULES} --policy utility --commands ${COMMANDS}
        --stop-at ${STOP} --checkpoint ${WORK}/p6_checkpoint.json)
run_cli(resume ${INPUT} --rules ${RULES} --policy utility --commands ${COMMANDS}
        --checkpoint ${WORK}/p6_checkpoint.json --out ${WORK}/p6_resumed.json)
# replay checks the recorded digest itself and exits 1 on a mismatch.
run_cli(replay ${WORK}/p6_record.json)
file(READ ${WORK}/p6_full.json full)
foreach(other p6_resumed.json)
    file(READ ${WORK}/${other} text)
    if(NOT full STREQUAL text)
        message(FATAL_ERROR "p6_full.json and ${other} differ")
    endif()
endforeach()
