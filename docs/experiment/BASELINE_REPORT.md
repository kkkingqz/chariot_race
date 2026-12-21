# Starter verification report — 2026-12-20

Scope: P0 input contracts and repository scaffolding only.

- Compiler: GCC 14.2.0 (Linux), C++20, -Wall -Wextra -Wpedantic -Werror.
- `python3 tools/smoke.py`: separately compiled native race_core object, linked contract tests and CLI. **38 checks, 0 failures**; help / validate-demo returned success; unsupported `run` rejected with exit 2. Sample JSON syntax parsed by Python, not loaded by C++.
- `python3 tools/check_structure.py`: 14 direct core includes matched allowlist, local work-document and manifest evidence links resolved.
- CMake/CTest binaries absent in the preparation environment. CMakeLists and three-platform CI provided but generation, CTest and Windows/macOS runs were **not executed** here.
- No race physics, deterministic replay, database integration or World integration tested; not yet implemented.

These results demonstrate a limited P0 portable build path and contract checks, not successful execution of a race.

# S0 + P1 verification report — 2026-12-21

Scope: lane model input (schema 2), ruleset, JSON adapter, P1 RaceSession with scripted pace.

- Toolchains: GCC 13.3.0 and Clang (Ubuntu 24.04), C++20, `-Wall -Wextra -Wpedantic -Werror`; CMake 3.28.3.
- `ctest`: 10/10 passed with GCC (Debug) and Clang (Debug), and with GCC Release. Contract tests 48 checks, session tests 50 checks, JSON adapter tests 17 checks, plus CLI tests (help, validate demo, validate files of schema 1 and 2, run file, run demo, usage error).
- Core-only build with `-DRACE_BUILD_CLI=OFF -DBUILD_TESTING=OFF -DRACE_BUILD_JSON=OFF` passed. `tools/check_structure.py` passed (64 direct core includes). `tools/smoke.py` passed.
- Evidence in tests: finish time of a single crew equals the hand calculation within 1 µs; inner lane wins at equal pace; no overlap in lane at any tick of the demo race; turn speed within the corner limit plus one tick of braking; same digest on replay, with advance in chunks of 1 and 7 ticks, and with reversed entry order; shared first place then third; tick guard faults without an outcome; dt 0.1 s vs 0.05 s finish times within 0.3 s.
- `race-cli run-demo` gave the same digest (90efacc1e4909948) in Debug and Release GCC builds on this machine. Windows/macOS CI and other compilers' digests were not run here.
- Not tested because not implemented: lane changes, contacts, Stamina, decisions, injuries, checkpoint.
