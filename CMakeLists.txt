cmake_minimum_required(VERSION 3.20)
project(ChariotRaceSimulation VERSION 0.5.0 LANGUAGES CXX)

option(RACE_BUILD_CLI "Build standalone command-line host" ON)
option(RACE_BUILD_JSON "Build the JSON file adapter (vendored nlohmann/json)" ON)
option(RACE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors (CI turns this on)" OFF)
option(RACE_BUILD_PRESENTATION "Build presentation boundary and JSONL adapter (ADR-0005)" ON)
if(RACE_BUILD_CLI AND NOT (RACE_BUILD_PRESENTATION AND RACE_BUILD_JSON))
    # The CLI reads JSON inputs and writes presentation streams, so it goes
    # when either of them goes.
    message(STATUS "RACE_BUILD_PRESENTATION or RACE_BUILD_JSON is OFF: race-cli is not built")
    set(RACE_BUILD_CLI OFF)
endif()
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

# The scripted presentation demo is compiled into these targets; without fused
# multiply-add its golden stream comes out the same with Clang (which fuses by
# default) and GCC. Only presentation targets: the race core keeps its own
# numeric profile (ADR-0009).
function(race_presentation_numbers target)
    if(NOT MSVC)
        target_compile_options(${target} PRIVATE -ffp-contract=off)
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

# G2 roster and race setup (ADR-0019): a pool of drivers, horses, chariots,
# tracks and race types, and a setup that picks a race from it.
add_library(race_roster STATIC src/roster/roster.cpp)
add_library(chariot::race_roster ALIAS race_roster)
target_link_libraries(race_roster PUBLIC chariot::race_core)
set_target_properties(race_roster PROPERTIES CXX_EXTENSIONS OFF)
race_warnings(race_roster)

if(RACE_BUILD_JSON)
    add_library(race_json STATIC adapters/race_json/src/race_json.cpp)
    add_library(chariot::race_json ALIAS race_json)
    target_include_directories(race_json PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/adapters/race_json/include>)
    target_include_directories(race_json SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
    target_link_libraries(race_json PUBLIC chariot::race_core chariot::race_policies chariot::race_roster)
    set_target_properties(race_json PROPERTIES CXX_EXTENSIONS OFF)
    race_warnings(race_json)
endif()


if(RACE_BUILD_PRESENTATION)
    # Presentation boundary: depends on race_core public headers; core never depends on it.
    add_library(race_presentation STATIC src/presentation/presentation.cpp src/presentation/session_projection.cpp)
    add_library(chariot::race_presentation ALIAS race_presentation)
    target_link_libraries(race_presentation PUBLIC chariot::race_core)
    set_target_properties(race_presentation PROPERTIES CXX_EXTENSIONS OFF)
    race_warnings(race_presentation)
    race_presentation_numbers(race_presentation)

    # Adapter: race-presentation/1 JSON Lines writer.
    add_library(race_present_jsonl STATIC adapters/presentation_jsonl/src/jsonl_presenter.cpp)
    add_library(chariot::race_present_jsonl ALIAS race_present_jsonl)
    target_include_directories(race_present_jsonl PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/adapters/presentation_jsonl/include>
    )
    target_link_libraries(race_present_jsonl PUBLIC chariot::race_presentation)
    set_target_properties(race_present_jsonl PROPERTIES CXX_EXTENSIONS OFF)
    race_warnings(race_present_jsonl)
    race_presentation_numbers(race_present_jsonl)
endif()

if(RACE_BUILD_CLI)
    # The game host (G3) is a small library so that tests drive it in memory.
    add_library(race_game_host STATIC apps/race_cli/game_host.cpp)
    target_include_directories(race_game_host PUBLIC apps/race_cli)
    target_link_libraries(race_game_host PUBLIC chariot::race_core chariot::race_json chariot::race_roster
                          chariot::race_present_jsonl)
    race_warnings(race_game_host)
    race_presentation_numbers(race_game_host)

    add_executable(race-cli apps/race_cli/main.cpp)
    target_link_libraries(race-cli PRIVATE chariot::race_core chariot::race_policies chariot::race_json
                          chariot::race_present_jsonl race_game_host)
    target_include_directories(race-cli PRIVATE fixtures)
    race_warnings(race-cli)
    race_presentation_numbers(race-cli)
endif()

if(BUILD_TESTING)
    add_executable(race-contract-tests tests/contracts_test.cpp)
    target_link_libraries(race-contract-tests PRIVATE chariot::race_core)
    target_include_directories(race-contract-tests PRIVATE fixtures)
    race_warnings(race-contract-tests)
    add_test(NAME contract-validation COMMAND race-contract-tests)
    if(RACE_BUILD_PRESENTATION)
        add_executable(race-presentation-tests tests/presentation_test.cpp)
        target_link_libraries(race-presentation-tests PRIVATE chariot::race_present_jsonl)
        target_include_directories(race-presentation-tests PRIVATE fixtures)
        race_warnings(race-presentation-tests)
        race_presentation_numbers(race-presentation-tests)
        add_test(NAME presentation-contract COMMAND race-presentation-tests)

        add_executable(race-projection-tests tests/projection_test.cpp)
        target_link_libraries(race-projection-tests PRIVATE chariot::race_present_jsonl chariot::race_policies)
        target_include_directories(race-projection-tests PRIVATE fixtures)
        race_warnings(race-projection-tests)
        race_presentation_numbers(race-projection-tests)
        add_test(NAME presentation-session COMMAND race-projection-tests)
    endif()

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

    add_executable(race-surface-tests tests/surfaces_test.cpp)
    target_link_libraries(race-surface-tests PRIVATE chariot::race_core chariot::race_policies)
    target_include_directories(race-surface-tests PRIVATE fixtures)
    race_warnings(race-surface-tests)
    add_test(NAME surfaces-g1 COMMAND race-surface-tests)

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

        add_executable(race-roster-tests tests/roster_test.cpp)
        target_link_libraries(race-roster-tests PRIVATE chariot::race_json chariot::race_roster)
        target_compile_definitions(race-roster-tests PRIVATE CHARIOT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
        race_warnings(race-roster-tests)
        add_test(NAME roster-g2 COMMAND race-roster-tests)
    endif()

    if(RACE_BUILD_CLI)
        add_executable(race-game-host-tests tests/game_host_test.cpp)
        target_link_libraries(race-game-host-tests PRIVATE race_game_host chariot::race_policies)
        target_include_directories(race-game-host-tests SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
        target_compile_definitions(race-game-host-tests PRIVATE CHARIOT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
        race_warnings(race-game-host-tests)
        add_test(NAME game-host-g3 COMMAND race-game-host-tests)
    endif()

    if(RACE_BUILD_CLI)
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
        add_test(NAME cli-roster COMMAND race-cli roster ${FX}/roster/default_roster.json5 --relations ${FX}/roster/default_relations.json5)
        # H4 (ADR-0026): a relations file naming a character the roster lacks is refused.
        add_test(NAME cli-roster-bad-relations COMMAND race-cli roster ${FX}/roster/default_roster.json5
                 --relations ${FX}/roster/bad_relations.json)
        set_tests_properties(cli-roster-bad-relations PROPERTIES WILL_FAIL TRUE)
        add_test(NAME cli-build COMMAND race-cli build ${FX}/roster/default_roster.json5 ${FX}/roster/default_setup.json5
                 --relations ${FX}/roster/default_relations.json5 --out ${CMAKE_CURRENT_BINARY_DIR}/built_default.json)
        add_test(NAME cli-build-validates COMMAND race-cli validate ${CMAKE_CURRENT_BINARY_DIR}/built_default.json)
        set_tests_properties(cli-build-validates PROPERTIES DEPENDS cli-build)
        # H1 (ADR-0023): a setup with its own track; a crew out of control behind
        # wrecks no longer keeps the race from ending (it used to hit the tick guard).
        add_test(NAME cli-build-own-track COMMAND race-cli build ${FX}/roster/default_roster.json5
                 ${FX}/roster/stuck_out_of_control_setup.json
                 --relations ${FX}/roster/default_relations.json5 --out ${CMAKE_CURRENT_BINARY_DIR}/built_own_track.json)
        add_test(NAME cli-run-own-track COMMAND race-cli run ${CMAKE_CURRENT_BINARY_DIR}/built_own_track.json
                 --rules ${FX}/rules/baseline.json --policy utility)
        set_tests_properties(cli-run-own-track PROPERTIES DEPENDS cli-build-own-track)
        add_test(NAME cli-build-waiting-crews COMMAND race-cli build ${FX}/roster/default_roster.json5
                 ${FX}/roster/two_waiting_crews_setup.json
                 --relations ${FX}/roster/default_relations.json5 --out ${CMAKE_CURRENT_BINARY_DIR}/built_waiting_crews.json)
        add_test(NAME cli-run-waiting-crews COMMAND race-cli run ${CMAKE_CURRENT_BINARY_DIR}/built_waiting_crews.json
                 --rules ${FX}/rules/baseline.json --policy utility)
        set_tests_properties(cli-run-waiting-crews PROPERTIES DEPENDS cli-build-waiting-crews)
        add_test(NAME cli-serve COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;serve;${FX}/roster/default_roster.json5;--relations;${FX}/roster/default_relations.json5;--rules;${FX}/rules/baseline.json"
                 -DINPUT=${FX}/session/default_commands.jsonl -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/serve_session.cmake)
        add_test(NAME cli-serve-usage COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;serve;${FX}/roster/default_roster.json5;--script;x.json" -DEXPECTED=2
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_exit.cmake)
        add_test(NAME cli-serve-bad-roster COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;serve;${FX}/roster/default_setup.json5" -DEXPECTED=1
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_exit.cmake)
        add_test(NAME cli-build-refuses COMMAND race-cli build ${FX}/roster/default_roster.json5 ${FX}/lanes/oval_v5.json)
        set_tests_properties(cli-build-refuses PROPERTIES WILL_FAIL TRUE)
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
        add_test(NAME cli-present-demo-golden
            COMMAND ${CMAKE_COMMAND}
                -DRACE_CLI=$<TARGET_FILE:race-cli>
                -DGOLDEN=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/presentation/scripted_demo.jsonl
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/present-demo.jsonl
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/present_demo_golden.cmake)
        # Pacing changes timing only, never the bytes of the stream.
        add_test(NAME cli-present-demo-paced-golden
            COMMAND ${CMAKE_COMMAND}
                -DRACE_CLI=$<TARGET_FILE:race-cli>
                -DGOLDEN=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/presentation/scripted_demo.jsonl
                -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/present-demo-paced.jsonl
                -DPACE=1000
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/present_demo_golden.cmake)
        add_test(NAME cli-present-demo-bad-pace COMMAND race-cli present-demo --pace fast)
        set_tests_properties(cli-present-demo-bad-pace PROPERTIES WILL_FAIL TRUE)
        if(NOT WIN32)
            # A reader that leaves early must not kill or fail the host.
            add_test(NAME cli-present-demo-closed-reader
                COMMAND ${CMAKE_COMMAND}
                    -DRACE_CLI=$<TARGET_FILE:race-cli>
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/present_demo_closed_reader.cmake)
        endif()
        # Stage V6: a real race shown as race-presentation/1.
        set(PRESENT_ARGS present;${FX}/lanes/oval_v5.json;--rules;${FX}/rules/baseline.json;--policy;utility;--scope;debug;--every;5)
        # The race core keeps its own float settings (ADR-0009), so the golden
        # is pinned to the platform it was made on: Linux x86_64.
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
            add_test(NAME cli-present-race-golden COMMAND ${CMAKE_COMMAND}
                     "-DCMD=$<TARGET_FILE:race-cli>;${PRESENT_ARGS};--out;${CMAKE_CURRENT_BINARY_DIR}/oval_race.jsonl"
                     -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/oval_race.jsonl
                     -DGOLDEN=${FX}/presentation/oval_race.jsonl
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/present_race_golden.cmake)
            # The game window's tests replay recorded sessions of the real host
            # (G4); they must still match what the host answers today.
            find_package(Python3 COMPONENTS Interpreter)
            if(Python3_FOUND)
                add_test(NAME game-transcripts-current
                         COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/viewer/tool/record_game_transcript.py
                                 $<TARGET_FILE:race-cli> ${CMAKE_CURRENT_SOURCE_DIR}/viewer/apps/race_viewer/test/data --check)
            endif()
        endif()
        add_test(NAME cli-present-race COMMAND race-cli present ${FX}/lanes/oval_v2.json --rules ${FX}/rules/baseline.json
                 --script ${FX}/lanes/oval_script.json --out ${CMAKE_CURRENT_BINARY_DIR}/oval_v2_race.jsonl)
        add_test(NAME cli-present-badges-sparse COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;present;${FX}/lanes/oval_v3.json;--rules;${FX}/rules/baseline.json;--policy;utility;--every;25"
                 -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/oval_v3_sparse.jsonl
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/present_badges.cmake)
        add_test(NAME cli-present-player-refused COMMAND ${CMAKE_COMMAND}
                 "-DCMD=$<TARGET_FILE:race-cli>;present;${FX}/lanes/oval_v4_player.json;--policy;utility"
                 -DEXPECTED=1 -P ${EXPECT})
        foreach(case "every;--every;0" "scope;--scope;secret" "pace;--pace;fast"
                     "commands;--commands;${FX}/lanes/oval_v4_player_journal.jsonl")
            list(POP_FRONT case name)
            add_test(NAME cli-present-bad-${name} COMMAND ${CMAKE_COMMAND}
                     "-DCMD=$<TARGET_FILE:race-cli>;present;${FX}/lanes/oval_v4.json;${case}"
                     -DEXPECTED=2 -P ${EXPECT})
        endforeach()
        if(EXISTS /dev/full)
            # A failed write to a file is a failure, unlike a reader that left.
            add_test(NAME cli-present-demo-full-disk
                COMMAND ${CMAKE_COMMAND}
                    -DRACE_CLI=$<TARGET_FILE:race-cli>
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/present_demo_write_failed.cmake)
        endif()
    endif()
endif()
