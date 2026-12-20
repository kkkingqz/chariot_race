# Local time and deterministic execution

Status: working design, not implemented P0. See ADR 0003.

## Timing
Use integer logical tick count with immutable tick duration (P0 input tickDurationUs). Initial candidate 0.1–0.2s, checked later. No frame/wall-clock dependency. Each crew may be in distinct sections; decision points are actor-local and tagged with unique IDs. A pending human decision stops simulation before any motion for that barrier. Autorace supplies intentions through the same decision mechanism. Splitting advance budget or changing presentation FPS must not affect outcome.

## Logical stages
1. Snapshot committed state and due triggers (section entry/intent refresh/explicit prior events).
2. Build situation and hard availability; gather all required choices without state mutation; wait if input absent.
3. Crew dynamics translates intentions to feasible actuation.
4. Predict motion for all crews from same snapshot.
5. Resolve swept contact/geometry interactions in documented deterministic order, ensuring consistent outcomes.
6. Apply motion, load, Stamina, Condition, injury, state changes and finish classification together.
7. Emit facts/trace/views; queue due decisions for defined next boundary.

If multiple boundaries or finish/contact occur within one tick, the resolution order must be specified, not left to array order or implicit callback sequence. Tests reorder entry arrays preserving IDs/grid. Stable tie-break rule for ambiguous contacts must be documented. Algorithm can be improved after test failure; prefer semantic fairness over accidental traversal.

## Determinism requirements
- Explicit seed + algorithm/version; deterministic streams keyed by actor/incident/domain as designed, stable sampling order; debug never consumes RNG.
- Store all accepted commands with decision point or tick; replay reuses same content/ruleset/policy version.
- Define canonical ordering of state and events; no pointer or wall-clock values in digest.
- Initially same supported build/platform profile. Cross-compiler/CPU bitwise identity is unproven and requires numeric profile, fixed-point or controlled floating point, tests. Do not claim it from using C++.
- Checkpoint later serializes logical time, committed state, pending decisions/commands, RNG state, policy state and event cursor, schema/ruleset versions and input digest.
- Reject incompatible checkpoint/ruleset, don't silently interpret.
- Telemetry frequency/off and batch chunking/observer must not change canonical results.

P0 deliberately only stores explicit seed, version and time configuration; does not implement RNG, ticking or replay.
