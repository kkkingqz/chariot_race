# Starter verification report — 2026-12-20

Scope: P0 input contracts and repository scaffolding only.

- Compiler: GCC 14.2.0 (Linux), C++20, -Wall -Wextra -Wpedantic -Werror.
- `python3 tools/smoke.py`: separately compiled native race_core object, linked contract tests and CLI. **38 checks, 0 failures**; help / validate-demo returned success; unsupported `run` rejected with exit 2. Sample JSON syntax parsed by Python, not loaded by C++.
- `python3 tools/check_structure.py`: 14 direct core includes matched allowlist, local work-document and manifest evidence links resolved.
- CMake/CTest binaries absent in the preparation environment. CMakeLists and three-platform CI provided but generation, CTest and Windows/macOS runs were **not executed** here.
- No race physics, deterministic replay, database integration or World integration tested; not yet implemented.

These results demonstrate a limited P0 portable build path and contract checks, not successful execution of a race.
