# Adapters

- `race_json/` — JSON file adapter (input, ruleset, scripted plan, roster and race setup; outcome and event writers; the race-session/1 command and message codec, docs/contracts/SESSION.md). Depends on public race contracts, race_policies and vendored nlohmann/json; race_core must not depend on it.
- `presentation_jsonl/` — race-presentation/1 JSON Lines writer (`JsonlPresenter`, docs/contracts/PRESENTATION.md). Depends on race_presentation; the Flutter viewer in `viewer/` reads only that stream.

Planned: optional Lua decision/injury policies, real world integration (DuckDB later), Workbench/UE presentation. Do not add links/downloads to core.
