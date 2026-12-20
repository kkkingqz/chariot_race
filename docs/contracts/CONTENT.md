# Content, fixtures and serialization

P0: typed C++ fixture in fixtures/demo_input.hpp, JSON example in fixtures/minimal_race_input.json. Example is strict JSON, syntactic subset of JSON5. It describes the same logical baseline but is not read by the current CLI. Do not claim parser support. Fields of C++ public structs use the same concepts; file casing is specified by example and must be pinned before production compatibility.

Future: file adapter parses JSON5 with explicit schema version and semantic validation via core `validateInput`; JSON parser never core dependency. Resolve content definitions (ruleset, tracks, component types, skill/effect configuration) into RaceInput before starting. Stable content IDs, version/hash of loaded rules, data-driven modding. File and in-memory path feed same typed API, test round trip.

Definitions and runtime state are distinct. Fixtures may use made-up numeric values for tests; not actual game balancing data. Include seed series and command log with experiment output. JSON/JSONL exports for outcome, events, telemetry, traces; version and order defined by adapter spec. Binary layout is not persistence.

Resource categories later: tracks / equipment / actions / race plans / policy rules / injury params / scenarios. Rules may become generic Formula or Lua resources only after explicit contracts; no arbitrary filesystem/OS access from mod scripts. No placeholder rules masquerading as completed physics.
