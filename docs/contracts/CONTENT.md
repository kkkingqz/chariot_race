# Content, fixtures and serialization

## Implemented (S0/P1)
- JSON adapter `race_json` (adapters/race_json) built on vendored nlohmann/json 3.11.3 (third_party/nlohmann, MIT). The core never includes it.
- Files: race input (schema 1, 2 or 3; schema 3 adds `attributes`, `skills`, `traits` per character and `componentTypes`), ruleset, scripted plan (pace per crew and section, wished lane per section, lane change mode careful/forced). Comments are allowed (JSON5 stand-in); unknown fields, duplicate keys, wrong types, out-of-range numbers and unknown enum names are errors with a path. Every ruleset field is required (no hidden defaults behind a ruleset ID). The ruleset holds physical constants only; decisions are race checks (ADR-0010) and behaviour formulas keep their own settings (ADR-0011), not yet in files. Pace values must be finite and nonnegative; the CLI also rejects plans naming crews or sections that are not in the race. Field names follow fixtures/lanes/oval_v2.json and fixtures/rules/baseline.json.
- Schema 3 component parameters (unknown names and out-of-range values are errors; missing ones take the default): frame `massKg` 50..400 (150), `handling` 0.5..1.5 (1), `durability` 0.1..5 (1); running_gear `rollingDrag` 0..0.3 (0), `handling` 0.5..1.5 (1), `durability` 0.1..5 (1); harness `transfer` 0.5..1.2 (1), `control` 0.5..1.5 (1), `durability` 0.1..5 (1). A character's missing attributes are 3 and missing skills count as 3; Stamina 100 is a typical maximum. Schema 3 fields in an earlier schema are errors.
- Ruleset: `horseTopSpeedMps` (average fresh horse, below `maxSpeedMps`, the hard guard) and `accelerationMps2` (average fresh horse) are the bases of the performance formulas.
- Writers: canonical input, `race-outcome` JSON, events as JSONL (one fact per line).
- Tests: file fixtures equal the typed fixtures, round trip, strict checks.

## Earlier P0 notes

P0: typed C++ fixture in fixtures/demo_input.hpp, JSON example in fixtures/minimal_race_input.json. Example is strict JSON, syntactic subset of JSON5. It describes the same logical baseline but is not read by the current CLI. Do not claim parser support. Fields of C++ public structs use the same concepts; file casing is specified by example and must be pinned before production compatibility.

Future: file adapter parses JSON5 with explicit schema version and semantic validation via core `validateInput`; JSON parser never core dependency. Resolve content definitions (ruleset, tracks, component types, skill/effect configuration) into RaceInput before starting. Stable content IDs, version/hash of loaded rules, data-driven modding. File and in-memory path feed same typed API, test round trip.

Definitions and runtime state are distinct. Fixtures may use made-up numeric values for tests; not actual game balancing data. Include seed series and command log with experiment output. JSON/JSONL exports for outcome, events, telemetry, traces; version and order defined by adapter spec. Binary layout is not persistence.

Resource categories later: tracks / equipment / actions / race plans / policy rules / injury params / scenarios. Rules may become generic Formula or Lua resources only after explicit contracts; no arbitrary filesystem/OS access from mod scripts. No placeholder rules masquerading as completed physics.
