# Race API contract (draft v0.2)

## Status and scope
Implemented: typed inputs schema 1 and 2 and validation (contracts.hpp, validate.hpp), Ruleset (rules.hpp), the P1 session (session.hpp: create, advance, view, events, outcome, digest) with the policy port (policy.hpp). Not yet available: commands (`submit`), waiting for input, checkpoint, lane changes, contacts, Stamina use, injuries. The rest of this document specifies them as targets for P2–P6.

## Implemented P1 session
- `RaceSession::create(RaceInput, Ruleset, shared_ptr<const ICrewPolicy>)` validates input and ruleset, places the start grid and returns issues instead of a session on any error. The Ruleset's ID and version must equal the input's `rulesetId`/`rulesetVersion` (`ruleset_mismatch`); a missing policy is `invalid_policy`. Issue paths use input indices, e.g. `crews[5].startRow`.
- `advance(n)` runs up to n logical ticks and stops at `completed` or `faulted`. Any split of the same total gives the same state.
- `view()` returns tick, time, status and per crew: status, completed laps (−1 behind the line), section, fraction, lane, speed, `progressMeters` along lane 0, blocked flag, finish time and place (place only once completed).
- `events(after)` returns facts in order: `started`, `section_entered`, `lap_completed`, `finish_crossed`, `completed`, `faulted`. Within a tick facts are ordered by time, then crewId, then type. `tick` is the tick whose stage produced the fact (also for `completed`/`faulted`). Front-row crews get `section_entered` for section 0 at time 0; rear rows get it when they cross the line.
- `outcome()` exists only when completed: race and ruleset identity, seed, ticks, digest, classification (ADR-0008), final Stamina per actor (unchanged until P3).
- Policies are asked at the start and after each section entry, in crewId order, from the same snapshot; the P1 intent is a target speed only.

## Schema 2 input (lane model, ADR-0007)
Adds `track.laneCount` (1..32), per-section open `laneCount` (≤ track lanes), turn `innerRadiusMeters` and `laneSpacingMeters` (positive, turns only), and `crews[].startRow` (0..63). Start slots (row, lane) are unique; lane must be open in the first section; rows must fit on the lap (checked at create with the ruleset's crew length). Schema 1 stays valid.

## Minimal P0 input
- schemaVersion=1, raceId, rulesetId/version, seed (uint64), tickDurationUs, maxTicks (computational guard).
- category horses per crew: 1/2/4.
- Track: trackId, laps, ordered sections (sectionId, kind, positive lengthMeters, positive nominal laneCount). Working P0 bounds: at least one section, lane count 1..32, laps >0; stable IDs nonempty. Different lane geometry/constraints need P2 design.
- CharacterSnapshot: characterId, role (driver/horse), currentStamina and maxStamina (finite nonnegative, max positive, current<=max; units are game-specific absolute Stamina); explicit unique IDs.
- CrewEntry: crewId, driverId, ordered horseIds matching category, startLane (0-based index in first section, for P0 one crew per lane), frame/runningGear/harness type IDs, control mode auto/player_driver/owner_observed. At least 1 crew. Every actor included exactly once in fixture (P0 profile).
- P0 function `validateInput(const RaceInput&)` returns issues with stable code and field path; empty means valid P0 input. No external world eligibility, calendar or physics proof. It is pure. Input-invalid does not partially mutate simulation.
- P0 validation bounds are conservative technical constraints, not GDD decisions: max tick duration 1s, lane count cap, distinct start lanes; future grid geometry may permit longitudinal rows.

Units: length meters, time integer microseconds/ticks, lane index unsigned and 0-based; Stamina resource units; future speed meters per second, lateral meters. Finite numbers only. IDs opaque strings, case-sensitive; never use array index as public identity. Type ID can recur between crews (GDD unlocked type abstraction), character and crew IDs unique within scope.

## Full input projection (P3/P4 target)
Add race-relevant physical & mental attributes, skills, existing injuries and effects, known-goal context, directed relationships for relevant actors, RacePlan, derived effects with provenance, component definitions/geometry, track curvature/surface/obstacles; ruleset hash and world snapshot/revisions where applicable. RaceInput is sufficient and immutable, not universal Character or serialized entire world. Exact catalog TBD; don't silently substitute invented values for unknown required data. Validation of detailed rule sets and numeric profile evolves by version.

## Planned session API
```cpp
// Sketch only, intentionally not compiled before P1/P4 semantics.
create(validatedInput, explicitPolicyPorts) -> SessionOrError
advance(maxLogicalTicks) -> StepResult
submit(RaceCommand) -> CommandResult
view(ViewScope) -> RaceView
events(cursor) -> EventPage
outcome() -> OutcomeOrError
checkpoint() -> CheckpointOrError
```

States: ready/running/waiting_for_input/completed/faulted/aborted. Starting valid input establishes state; advance bounded by integer logical ticks, must stop at unresolved input. Zero/bad budget semantics to specify. No host clocks/timing. Outcome only when completed; no partial/made-up result on fault. Checkpoint/resume later.

## Command (target)
race ID, unique command ID, actor/crew ID, decisionPoint ID and/or target tick, action kind/target, semantic mode direct driver vs owner signal. Validate actor/control authority, availability, tick/point, shape, duplication. Rejected command produces error reason, no hidden effect. Accepted action is intent/signal, not guaranteed movement success. Log accepted commands in stable order and version. Input query does not mutate state.

## Query/view (target)
Explicit projection with clock/status, map progress, positions, public classification, eligible controls, authorized crew state. Debug view can include full hidden values and trace; do not expose in normal gameplay by default. UI interpolation not authoritative.

## Events (target)
Versioned fact with race/event IDs, tick/subtick, type, subject/related IDs, causality/incident IDs, structured payload. started, section_entered, decision_taken, horse_refused, pass_completed, contact, condition damage, injury_sustained, component_failure, actor_incapacitated, crew_withdrawn, finish_crossed, completed. Commands rejected belong to diagnostics/protocol, not necessarily world events. Event ordering and schema documented when implemented. Telemetry (sampled coordinates/values) and DecisionTrace (considered alternatives) separate and optional. No required outcome effects hidden in debug log.

## Outcome (target)
Version, race ID, input/ruleset/seed/digest, classification entries with statuses, valid time/place only when finished (tie/DNF rules explicit), reason for DNF, final Stamina per actor, local injury/death facts with incident identity, meaningful semantic events/aggregates. Equipment condition can be reported but does not become permanent degradation. Outcome is a completed fact/result for coordinated external application. It does not itself execute world commands or award XP/money.

## Errors, version and policy portability
Return typed reasons for malformed input, duplicate IDs, unsupported versions, invalid commands, session fault, incomplete outcome. No silent coercion/drop. distinguish invalid request from internal fault and sporting DNF. Version of external schema != ruleset behavior version. Future checkpoint/profile separately versioned. Explicit immutable inputs and controlled policy ports; if policy state exists it must be replayable. P0 contract uses stdlib value types, no serialization of C++ memory representations. Avoid prematurely locking unstable storage schema.
