# Allowed dependencies

Dependency arrow means "imports / links to".

```text
race-cli --> race_core + race_policies + race_json + race_roster
race-tests --> race_core (+ race_policies, race_json, race_roster)
race_policies (scripted reference policy) --> race_core/public ports
race_json (file adapter) --> race_core/public + race_policies + race_roster + third_party/nlohmann (vendored, MIT)
race_roster (roster and race setup, ADR-0019) --> race_core/public (headers chariot/race_roster/)
future race-lua-policy --> race_core/public + Lua
future reference-policies --> race_core/public ports
race_presentation --> race_core/public (headers chariot/presentation/, ADR-0005)
race_present_jsonl --> race_presentation + race_core/public (headers chariot/presentation_jsonl/)
race-cli --> race_present_jsonl
race-cli --> race_game_host
race_game_host (race-cli serve, ADR-0020) --> race_core + race_json + race_roster + race_presentation + race_present_jsonl
viewer/ (Flutter, ADR-0006) --> race-presentation/1 and race-session/1 lines of a child process only (ADR-0020), no C++ link
future workbench --> race_core/public + presentation
future world-race integration --> race_core/public + world public APIs
race_core --> C++20 standard library
```

The build needs no network: the one third-party library is vendored in third_party/. `-DRACE_BUILD_JSON=OFF` builds the core and policies without it; `-DRACE_BUILD_PRESENTATION=OFF` leaves out race_presentation and race_present_jsonl (and race-cli, which needs them). Core must not include `chariot/presentation/`, and its build and CI must not require Flutter ([PRESENTATION.md](../contracts/PRESENTATION.md)).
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
