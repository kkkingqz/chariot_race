cmake_minimum_required(VERSION 3.20)
project(ChariotRaceSimulation VERSION 0.5.0 LANGUAGES CXX)

option(RACE_BUILD_CLI "Build standalone command-line host" ON)
option(RACE_BUILD_JSON "Build the JSON file adapter (vendored nlohmann/json)" ON)
option(RACE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors (CI turns this on)" OFF)
include(CTest)

function(race_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
        if(RACE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(RACE_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

# Core: no JSON, files, clock, UE or DB (ADR-0001, DEPENDENCIES.md).
add_library(race_core STATIC
    src/core/validate.cpp
    src/core/actions.cpp
    src/core/injuries.cpp
    src/core/replay.cpp
    src/core/checks.cpp
    src/core/formulas.cpp
    src/core/rules.cpp
    src/core/random.cpp
    src/core/track_model.cpp
    src/core/kinematics.cpp
    src/core/session.cpp
)
add_library(chariot::race_core ALIAS race_core)
target_include_directories(race_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(race_core PUBLIC cxx_std_20)
set_target_properties(race_core PROPERTIES CXX_EXTENSIONS OFF)
race_warnings(race_core)

# Reference policies outside the core, behind the ICrewPolicy port.
add_library(race_policies STATIC src/policies/scripted.cpp src/policies/utility.cpp)
add_library(chariot::race_policies ALIAS race_policies)
target_link_libraries(race_policies PUBLIC chariot::race_core)
set_target_properties(race_policies PROPERTIES CXX_EXTENSIONS OFF)
race_warnings(race_policies)

# P6 fake world: an in-memory stand-in for the world owners (tests only).
add_library(race_world_fake STATIC src/world_fake/world.cpp)
add_library(chariot::race_world_fake ALIAS race_world_fake)
target_link_libraries(race_world_fake PUBLIC chariot::race_core)
set_target_properties(race_world_fake PROPERTIES CXX_EXTENSIONS OFF)
race_warnings(race_world_fake)

if(RACE_BUILD_JSON)
    add_library(race_json STATIC adapters/race_json/src/race_json.cpp)
    add_library(chariot::race_json ALIAS race_json)
    target_include_directories(race_json PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/adapters/race_json/include>)
    target_include_directories(race_json SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
    target_link_libraries(race_json PUBLIC chariot::race_core chariot::race_policies)
    set_target_properties(race_json PROPERTIES CXX_EXTENSIONS OFF)
    race_warnings(race_json)
endif()

if(RACE_BUILD_CLI AND RACE_BUILD_JSON)
    add_executable(race-cli apps/race_cli/main.cpp)
    target_link_libraries(race-cli PRIVATE chariot::race_core chariot::race_policies chariot::race_json)
    target_include_directories(race-cli PRIVATE fixtures)
    race_warnings(race-cli)
endif()

if(BUILD_TESTING)
    add_executable(race-contract-tests tests/contracts_test.cpp)
    target_link_libraries(race-contract-tests PRIVATE chariot::race_core)
    target_include_directories(race-contract-tests PRIVATE fixtures)
    race_warnings(race-contract-tests)
    add_test(NAME contract-validation COMMAND race-contract-tests)

    add_executable(race-session-tests tests/session_test.cpp)
    target_link_libraries(race-session-tests PRIVATE chariot::race_core chariot::race_policies)
    target_include_directories(race-session-tests PRIVATE fixtures)
    race_warnings(race-session-tests)
    add_test(NAME session-p1 COMMAND race-session-tests)

    add_executable(race-decision-tests tests/decisions_test.cpp)
    target_link_libraries(race-decision-tests PRIVATE chariot::race_core chariot::race_policies)
    target_include_directories(race-decision-tests PRIVATE fixtures)
    race_warnings(race-decision-tests)
    add_test(NAME decisions-p4 COMMAND race-decision-tests)

    add_executable(race-incident-tests tests/incidents_test.cpp)
    target_link_libraries(race-incident-tests PRIVATE chariot::race_core chariot::race_policies)
    target_include_directories(race-incident-tests PRIVATE fixtures)
    race_warnings(race-incident-tests)
    add_test(NAME incidents-p5 COMMAND race-incident-tests)

    add_executable(race-integration-tests tests/integration_test.cpp)
    target_link_libraries(race-integration-tests PRIVATE chariot::race_core chariot::race_policies chariot::race_world_fake)
    target_include_directories(race-integration-tests PRIVATE fixtures)
    race_warnings(race-integration-tests)
    add_test(NAME integration-p6 COMMAND race-integration-tests)

    if(RACE_BUILD_JSON)
        add_executable(race-json-tests tests/json_test.cpp)
        target_link_libraries(race-json-tests PRIVATE chariot::race_json)
        target_include_directories(race-json-tests PRIVATE fixtures)
        target_compile_definitions(race-json-tests PRIVATE CHARIOT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
        race_warnings(race-json-tests)
        add_test(NAME json-adapter COMMAND race-json-tests)
    endif()

    if(RACE_BUILD_CLI AND RACE_BUILD_JSON)
        set(FX ${CMAKE_CURRENT_SOURCE_DIR}/fixtures)
        add_test(NAME cli-help COMMAND race-cli --help)
        add_test(NAME cli-validate-demo COMMAND race-cli validate-demo)
        add_test(NAME cli-validate-file COMMAND race-cli validate ${FX}/lanes/oval_v2.json)
        add_test(NAME cli-validate-p0-file COMMAND race-cli validate ${FX}/minimal_race_input.json)
        add_test(NAME cli-run-file COMMAND race-cli run ${FX}/lanes/oval_v2.json
                 --rules ${FX}/rules/baseline.json --script ${FX}/lanes/oval_script.json)
        add_test(NAME cli-run-demo COMMAND race-cli run-demo)
        add_test(NAME cli-validate-actors-file COMMAND race-cli validate ${FX}/lanes/oval_v3.json)
        add_test(NAME cli-run-actors-file COMMAND race-cli run ${FX}/lanes/oval_v3.json
                 --rules ${FX}/rules/baseline.json --script ${FX}/lanes/oval_script.json)
        add_test(NAME cli-catalog COMMAND race-cli catalog)
        add_test(NAME cli-injuries COMMAND race-cli injuries)
        add_test(NAME cli-run-injuries COMMAND race-cli run ${FX}/lanes/oval_v4.json --rules ${FX}/rules/baseline.json
                 --policy utility --injuries ${FX}/catalog/injuries.json)
        add_test(NAME cli-validate-decisions-file COMMAND race-cli validate ${FX}/lanes/oval_v4.json)
        add_test(NAME cli-run-utility COMMAND race-cli run ${FX}/lanes/oval_v4.json --rules ${FX}/rules/baseline.json
                 --policy utility --catalog ${FX}/catalog/starter.json --trace ${CMAKE_CURRENT_BINARY_DIR}/trace.jsonl
                 --events ${CMAKE_CURRENT_BINARY_DIR}/events_p4.jsonl)
        add_test(NAME cli-run-greedy COMMAND race-cli run ${FX}/lanes/oval_v4.json --rules ${FX}/rules/baseline.json --policy greedy)
        add_test(NAME cli-replay-journal COMMAND race-cli run ${FX}/lanes/oval_v4_player.json --rules ${FX}/rules/baseline.json
                 --policy utility --commands ${FX}/lanes/oval_v4_player_journal.jsonl)
        add_test(NAME cli-play-then-replay COMMAND ${CMAKE_COMMAND} -DCLI=$<TARGET_FILE:race-cli>
                 -DINPUT=${FX}/lanes/oval_v4_player.json -DRULES=${FX}/rules/baseline.json
                 -DANSWERS=${FX}/lanes/oval_v4_player_answers.jsonl -DWORK=${CMAKE_CURRENT_BINARY_DIR}
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_play_replay.cmake)
        set(EXPECT ${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_exit.cmake)
        add_test(NAME cli-play-with-commands COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;play;${FX}/lanes/oval_v4_player.json;--commands;${FX}/lanes/oval_v4_player_journal.jsonl"
                 -DEXPECTED=2 -P ${EXPECT})
        add_test(NAME cli-player-without-commands COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;run;${FX}/lanes/oval_v4_player.json;--policy;utility"
                 -DEXPECTED=1 -P ${EXPECT})
        add_test(NAME cli-bad-policy COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;run;${FX}/lanes/oval_v4.json;--policy;random"
                 -DEXPECTED=2 -P ${EXPECT})
        add_test(NAME cli-unsupported COMMAND ${CMAKE_COMMAND} "-DCMD=$<TARGET_FILE:race-cli>;run"
                 -DEXPECTED=2 -P ${EXPECT})
        add_test(NAME cli-resume-and-replay COMMAND ${CMAKE_COMMAND} -DCLI=$<TARGET_FILE:race-cli>
                 -DINPUT=${FX}/lanes/oval_v4_player.json -DRULES=${FX}/rules/baseline.json
                 -DCOMMANDS=${FX}/lanes/oval_v4_player_journal.jsonl -DSTOP=300 -DWORK=${CMAKE_CURRENT_BINARY_DIR}
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_resume.cmake)
        add_test(NAME cli-batch COMMAND race-cli batch ${FX}/lanes/oval_v4.json --rules ${FX}/rules/baseline.json
                 --policy utility --seeds 1..5 --out ${CMAKE_CURRENT_BINARY_DIR}/batch_summary.json)
        add_test(NAME cli-batch-player COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;batch;${FX}/lanes/oval_v4_player.json;--policy;utility;--seeds;1..3"
                 -DEXPECTED=1 -P ${EXPECT})
        add_test(NAME cli-batch-bad-seeds COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;batch;${FX}/lanes/oval_v4.json;--seeds;9..1"
                 -DEXPECTED=2 -P ${EXPECT})
        add_test(NAME cli-stop-without-checkpoint COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;run;${FX}/lanes/oval_v4.json;--stop-at;100"
                 -DEXPECTED=2 -P ${EXPECT})
        add_test(NAME cli-resume-wrong-input COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;resume;${FX}/lanes/oval_v4.json;--policy;utility;--checkpoint;${CMAKE_CURRENT_BINARY_DIR}/p6_checkpoint.json"
                 -DEXPECTED=1 -P ${EXPECT})
        set_tests_properties(cli-resume-and-replay PROPERTIES FIXTURES_SETUP p6_checkpoint)
        set_tests_properties(cli-resume-wrong-input PROPERTIES FIXTURES_REQUIRED p6_checkpoint)
        foreach(bad "-1" "1..3x" "1.5" "2,,3" "18446744073709551615..18446744073709551615x")
            string(MAKE_C_IDENTIFIER "${bad}" badName)
            add_test(NAME cli-batch-seeds-${badName} COMMAND ${CMAKE_COMMAND}
                     "-DCMD=$<TARGET_FILE:race-cli>;batch;${FX}/lanes/oval_v4.json;--seeds;${bad}"
                     -DEXPECTED=2 -P ${EXPECT})
        endforeach()
        add_test(NAME cli-stop-at-garbage COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;run;${FX}/lanes/oval_v4.json;--stop-at;100abc;--checkpoint;${CMAKE_CURRENT_BINARY_DIR}/never.json"
                 -DEXPECTED=2 -P ${EXPECT})
        add_test(NAME cli-bad-number COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;validate;${CMAKE_CURRENT_SOURCE_DIR}/tests/data/overflow_number.json"
                 -DEXPECTED=1 -P ${EXPECT})
    endif()
endif()
