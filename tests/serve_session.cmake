# Feeds race-cli serve (G3) the command lines of INPUT and checks the answer:
# exit 0, hello first, the race started, a decision, accepted commands, quit.
execute_process(COMMAND ${CMD} INPUT_FILE ${INPUT} RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code EQUAL 0)
    message(FATAL_ERROR "exit code ${code}: ${err}")
endif()
string(REGEX MATCH "^{\"kind\":\"session.hello\"" hello "${out}")
if(NOT hello)
    message(FATAL_ERROR "the first line is not session.hello")
endif()
foreach(expected "\"kind\":\"session.started\"" "\"kind\":\"begin\"" "\"kind\":\"session.decision\""
                 "{\"kind\":\"session.accepted\",\"cmd\":\"action\"}" "{\"kind\":\"session.accepted\",\"cmd\":\"signal\"}"
                 "{\"kind\":\"end\",\"reason\":\"aborted\"}" "{\"kind\":\"session.accepted\",\"cmd\":\"quit\"}")
    string(FIND "${out}" "${expected}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "missing ${expected}")
    endif()
endforeach()
string(FIND "${out}" "session.rejected" rejected)
if(NOT rejected EQUAL -1)
    message(FATAL_ERROR "a command was rejected")
endif()
