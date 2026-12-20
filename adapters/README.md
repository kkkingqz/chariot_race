# Adapters

`presentation_jsonl/` — race-presentation/1 JSON Lines writer (`JsonlPresenter`, docs/contracts/PRESENTATION.md), implemented in stage V1. Other runtime adapters are not implemented yet. Introduce independent targets for JSON5 file loading, optional Lua decision/injury policies, real world integration (DuckDB later), and Workbench/UE presentation. The Flutter viewer (planned, `viewer/`) reads only that stream. These targets may depend on public race contracts; race_core must not depend on them. Do not add links/downloads to core.
