# ADR 0001 — Standalone C++ core
Status: accepted-for-prototype. Date: 2026-12-20.

Context: target UE/Lua/DuckDB stack, but experiment must develop independently. Decision: standard C++20 lib with CMake/CTest; no UE, DB or script dependency in core. Serialization, CLI, Workbench and later Lua policies outside. Alternatives: full simulation-framework first; UE-only prototype; independent script implementation. Rejected for now: these impede isolation or introduce duplicate simulation. Consequences: core is portable, requires adapters later; data format choices not dictated by DB. Verify core-only build and contract tests.
