# Plays a race with answers from a file (race-cli play), then replays the
# recorded journal (race-cli run --commands) and requires identical outcomes
# and an identical journal. Arguments: CLI, INPUT, RULES, ANSWERS, WORK.
execute_process(COMMAND ${CLI} play ${INPUT} --rules ${RULES} --policy utility
                        --journal ${WORK}/play_journal.jsonl --out ${WORK}/play_outcome.json
                INPUT_FILE ${ANSWERS} OUTPUT_QUIET RESULT_VARIABLE played)
if(NOT played EQUAL 0)
    message(FATAL_ERROR "play exited with ${played}")
endif()
execute_process(COMMAND ${CLI} run ${INPUT} --rules ${RULES} --policy utility
                        --commands ${WORK}/play_journal.jsonl --journal ${WORK}/replay_journal.jsonl
                        --out ${WORK}/replay_outcome.json
                RESULT_VARIABLE replayed)
if(NOT replayed EQUAL 0)
    message(FATAL_ERROR "replay exited with ${replayed}")
endif()
foreach(pair "play_outcome.json;replay_outcome.json" "play_journal.jsonl;replay_journal.jsonl")
    list(GET pair 0 a)
    list(GET pair 1 b)
    file(READ ${WORK}/${a} ta)
    file(READ ${WORK}/${b} tb)
    if(NOT ta STREQUAL tb)
        message(FATAL_ERROR "${a} and ${b} differ")
    endif()
endforeach()
