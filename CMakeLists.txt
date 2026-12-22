cmake_minimum_required(VERSION 3.20)
project(ChariotRaceSimulation VERSION 0.1.0 LANGUAGES CXX)

option(RACE_BUILD_CLI "Build standalone command-line host" ON)
option(RACE_BUILD_PRESENTATION "Build presentation boundary and JSONL adapter (ADR-0005)" ON)
if(RACE_BUILD_CLI AND NOT RACE_BUILD_PRESENTATION)
    # The CLI writes presentation streams, so it goes when presentation goes.
    message(STATUS "RACE_BUILD_PRESENTATION=OFF: race-cli is not built")
    set(RACE_BUILD_CLI OFF)
endif()
include(CTest)

add_library(race_core STATIC src/core/validate.cpp)
add_library(chariot::race_core ALIAS race_core)
target_include_directories(race_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(race_core PUBLIC cxx_std_20)
set_target_properties(race_core PROPERTIES CXX_EXTENSIONS OFF)

function(race_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        # -ffp-contract=off: no fused multiply-add, so the golden streams come
        # out the same with Clang (which fuses by default) and GCC.
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -ffp-contract=off)
    endif()
endfunction()
race_warnings(race_core)

if(RACE_BUILD_PRESENTATION)
    # Presentation boundary: depends on race_core public headers; core never depends on it.
    add_library(race_presentation STATIC src/presentation/presentation.cpp)
    add_library(chariot::race_presentation ALIAS race_presentation)
    target_link_libraries(race_presentation PUBLIC chariot::race_core)
    set_target_properties(race_presentation PROPERTIES CXX_EXTENSIONS OFF)
    race_warnings(race_presentation)

    # Adapter: race-presentation/1 JSON Lines writer.
    add_library(race_present_jsonl STATIC adapters/presentation_jsonl/src/jsonl_presenter.cpp)
    add_library(chariot::race_present_jsonl ALIAS race_present_jsonl)
    target_include_directories(race_present_jsonl PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/adapters/presentation_jsonl/include>
    )
    target_link_libraries(race_present_jsonl PUBLIC chariot::race_presentation)
    set_target_properties(race_present_jsonl PROPERTIES CXX_EXTENSIONS OFF)
    race_warnings(race_present_jsonl)
endif()

if(RACE_BUILD_CLI)
    add_executable(race-cli apps/race_cli/main.cpp)
    target_link_libraries(race-cli PRIVATE chariot::race_core chariot::race_present_jsonl)
    target_include_directories(race-cli PRIVATE fixtures)
    race_warnings(race-cli)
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
        add_test(NAME presentation-contract COMMAND race-presentation-tests)
    endif()
    if(RACE_BUILD_CLI)
        add_test(NAME cli-help COMMAND race-cli --help)
        add_test(NAME cli-validate-demo COMMAND race-cli validate-demo)
        add_test(NAME cli-unsupported COMMAND race-cli run)
        set_tests_properties(cli-unsupported PROPERTIES WILL_FAIL TRUE)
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
        if(EXISTS /dev/full)
            # A failed write to a file is a failure, unlike a reader that left.
            add_test(NAME cli-present-demo-full-disk
                COMMAND ${CMAKE_COMMAND}
                    -DRACE_CLI=$<TARGET_FILE:race-cli>
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/present_demo_write_failed.cmake)
        endif()
    endif()
endif()
