# Allowed dependencies

Dependency arrow means "imports / links to".

```text
race-cli --> race_core
race-tests --> race_core
future race-json-adapter --> race_core/public
future race-lua-policy --> race_core/public + Lua
future reference-policies --> race_core/public ports
race_presentation --> race_core/public (headers chariot/presentation/, ADR-0005)
race_present_jsonl --> race_presentation + race_core/public (headers chariot/presentation_jsonl/)
race-cli --> race_present_jsonl
future viewer/ (Flutter, ADR-0006) --> race-presentation/1 stream only, no C++ link
future workbench --> race_core/public + presentation
future world-race integration --> race_core/public + world public APIs
race_core --> C++20 standard library
```

P0 builds race_core (validator), race_presentation, race_present_jsonl, race-cli and tests. No network/download dependencies. `-DRACE_BUILD_PRESENTATION=OFF` (with CLI off) builds the core alone. The Flutter viewer is planned ([PRESENTATION.md](../contracts/PRESENTATION.md)); core must not include `chariot/presentation/` and its build and CI must not require Flutter.
Core public headers live at include/chariot/race; implementation at src/core. Neither header nor implementation may import apps/, adapters/, fixtures/, scripts, third-party framework, UE or DuckDB. CLI composition root may choose adapters, produce output, read externally supplied files once supported.

Dependency declaration and ownership do not imply execution order. RaceSession explicitly orchestrates phases; data dependencies may be cyclic across logical ticks, not within unbounded reaction chains. Contract tests and core-only build guard independence. The P0 manifest and tools/check_structure.py check direct core/public textual includes against a small allowlist, plus local document links. It is a narrow guard, not a transitive dependency analyzer. Extend as needed; the core-only build remains important.

## Port design
Explicit constructor/factory injection for immutable definitions and policy functions. Limited read-only context plus typed return value; never hand a DecisionPolicy a mutable RaceSession, unrestricted world handle or service locator. Controlled RNG capability and policy state, if allowed, included in replay. Event publishing occurs after stage commit, cannot let listeners mutate that stage's state. Generic utilities should have no race-specific parameters; extract only after proof.

## Architecture review questions
- Is this dependency needed for local physics/decision/resolution or only world aftermath?
- Can the component run with fixture input without external services?
- What is the owner of each changed field?
- Is it a query, command, event, function or batch? What error is visible?
- Does update order, observer, container traversal, or FPS affect correctness?
- Can one replace the policy without changing core? What is versioned?
- Does the proposed abstraction have a second real consumer?
