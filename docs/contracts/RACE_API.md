# Race API contract (draft v0.6)

## Status and scope
Implemented: typed inputs schema 1, 2 and 3 and validation (contracts.hpp, validate.hpp), Ruleset (rules.hpp), the session (session.hpp: create, advance, view, events, outcome, digest) with the policy port (policy.hpp), the race checks port (checks.hpp, ADR-0010) and the behaviour formulas port (formulas.hpp, ADR-0011); P2 lane changes, contacts, loss of control, wrecks and narrow sections; P3 actors, equipment, crew capability and Stamina (ADR-0012); P4 action catalogue, utility decisions, horse reactions, race states, player commands with waiting for input, owner signals, command journal and decision trace (ADR-0013); P5 aggression (cut, press, strike), component failures, injuries from a catalogue, death by a chain of factors, DNF rules and outcome facts (ADR-0014); P6 journal replay, checkpoint and resume by re-simulation, batch runs over seeds and a fake world adapter (ADR-0015). Not yet available: decision rules behind the checks and the catalogues, tuned formulas (simple stand-ins only), injuries carried in from the world. The sections marked target below describe the longer-term shape.

## Implemented P1 session
- `RaceSession::create(RaceInput, Ruleset, shared_ptr<const ICrewPolicy>, shared_ptr<const IRaceChecks> = nullptr)`, or with `SessionPorts {policy, checks, formulas}` (ADR-0011), validates input and ruleset, places the start grid and returns issues instead of a session on any error. The Ruleset's ID and version must equal the input's `rulesetId`/`rulesetVersion` (`ruleset_mismatch`); a missing policy is `invalid_policy`. Issue paths use input indices, e.g. `crews[5].startRow`.
- `advance(n)` runs up to n logical ticks and stops at `completed` or `faulted`. Any split of the same total gives the same state.
- `view()` returns tick, time, status and per crew: status, completed laps (−1 behind the line), section, fraction, lane, speed, `progressMeters` along lane 0, blocked flag, finish time and place (place only once completed).
- `events(after)` returns facts in order: `started`, `section_entered`, `lap_completed`, `finish_crossed`, `completed`, `faulted`, and from P2 `lane_change_started`, `lane_change_completed`, `lane_change_failed`, `contact`, `control_lost`, `control_regained`, `crew_wrecked`. Within a tick, movement facts (section, lap, finish, lane change completed) are ordered by time, then crewId, then type; incident facts (contacts, failed or started changes, loss of control, wrecks) come in causal order of the tick's stages, so time never decreases but crewId order is not promised for them. `lane` is the target lane for lane_change_*, and the lane slid into for control_lost and crew_wrecked. `tick` is the tick whose stage produced the fact (also for `completed`/`faulted`). Front-row crews get `section_entered` for section 0 at time 0; rear rows get it when they cross the line.
- `outcome()` exists only when completed: race and ruleset identity, seed, ticks, digest, classification (ADR-0008), final Stamina per actor (actual, from P3).
- Policies are asked at the start, after each section entry, after a lane change ends or fails (retry delay), and on a situation (newly blocked, debris seen ahead, own lane closing ahead), in crewId order, from the same snapshot. The intent is a target speed and an optional one-lane change (careful: only with room on the target lane; forced: start anyway). The context adds lane, lane count, changing flag, blocked flag, debris ahead, open lanes of the next section, distance to the section end and per-lane "blocked ahead".

## Implemented P2 (lanes and incidents)
- Lane change: one lane at a time, lasting `laneChangeDurationUs`; the crew occupies both lanes meanwhile and its path length blends both. Refusals: `no_lane`, `lane_closed`, `lane_closing` (the target lane closes in the next section before the change can be done while the crew's own lane stays open), `no_room` (careful). The LaneChangeAttempt check can fail it (`failed`, speed by the LaneChangeSetbackSpeed formula).
- Contacts (`contact`, reason `side`, `rear`, `merge`, `obstacle`) carry `otherCrewId`, `incidentId` and `severityMps`. Side: a change or a slide overlapping a crew in the target lane (ForcedSideEntry: touch or back off with `no_room`). Merge: two crews changing into one lane with overlapping slots (MergeNotice and MergeChoice for driver and horses, MergeCrewAction, MergeContest, MergePullback; failures `yielded`, `braked`, `lost_merge`, `contact`). Rear: a crew that cannot get down to the speed of the one ahead within the room left, braking at the ruleset rate; severity is the speed left at the leader's rear. Obstacle: running into debris (from behind, from the side, or caught inside a new wreck's footprint); debris never counts as the crew that ran in. A pair gets at most one contact per tick, and the same pair touching again counts only after one of them starts a new change or slide. Severity is the ContactSeverity formula (baseline: relative speed, plus a side term for a change or slide). Contacts carry the incident of the check that led to them.
- Consequences: speed after a contact by the ContactSpeed formula; ControlLoss may take control for a time (`control_lost`, sliding into an open neighbour lane, speed falling by the ControlLossSpeed formula; the duration is clamped to what the race can still run); a slide into a racing crew alongside touches it if the SlideContact check says so; ControlRecovery ends it with `control_regained` (the crew stays in the lane it slid into; the event's `lane` is that lane) or `crew_wrecked` (reason `control`). A wreck is DNF (`dnfReason: wreck`) and stays as `wreckLengthMeters` of debris on its lanes until the end.
- Following: a crew brakes in time for a slower racing crew ahead in a lane it occupies (this counts as `blocked` for its policy). Debris and narrowings beyond the finish line on the last lap are ignored.
- Debris: each crew is asked ObstacleNotice once per wreck within `obstacleLookaheadMeters`; a crew that saw it brakes for it and its policy hears about it. Debris that blocks every lane stops the crews behind it; once everyone still racing stands still, the RaceStoppage check may end the race as `stopped_by_crash` (ADR-0017).
- At the finish a lane change or loss of control in progress simply ends, without an event.
- Narrow sections: a lane closed ahead is braked for (stop and wait for a gap) once NarrowingApproach says the driver reacts in time; a crew that enters a closed lane, also by a slide or a change, wrecks (reason `narrow`).
- View adds `targetLane`, `laneChangeProgress`, `driftLane`, `controlLost`, `wreck`.

## Implemented G1 (section surfaces, ADR-0018)
- Input schema 5: rough sections may carry `roughness` (0..1), obstacle sections carry `obstacles` (`obstacleId`, `atFraction`, `lanes`). Validation code `invalid_surface`.
- Rough ground: a RoughSpeed limit braked for in advance; on entry the RoughGround check (with the RoughShock formula's jolt) may cost control (`control_lost` reason `rough`).
- Fixed obstacles: TrackObstacleNotice once per crew, obstacle and lap within `obstacleLookaheadMeters`; a crew that noticed brakes to the ObstacleApproachSpeed formula's speed and its policy sees a hazard; at the obstacle the ObstacleCrossing check gives `obstacle_cleared` (ObstacleClearSpeed) or a `contact` reason `obstacle` with `obstacleId` and no `otherCrewId` (ObstacleImpact severity, usual consequences). Event schema 6.

## Implemented P3 (actors and performance, ADR-0012)
- Schema 3 input: character attributes (strength, agility, endurance, temperament, intelligence, pride, will; 1..6; a missing one is 3), skills (ID -> 1..6; a missing skill counts as 3), traits; component types (frame, running_gear, harness) with known named parameters (CONTENT.md). Earlier schemas run with average actors and baseline equipment.
- Stamina is in absolute units of the world: 100 is a typical actor's maximum. A larger maximum lasts longer at the same pace.
- Control regained into a taken slot: the RegainLane check picks the slide lane or the crew's own lane; the crew settles only into a free slot, otherwise it stays out of control a little longer (`decisionRetryUs`) and is asked again.
- Each tick a crew's top speed, acceleration, handling and coordination come from the HorseCapability and CrewCapability formulas (weak link, fatigue, driver, equipment and its condition); the corner limit is the CornerSpeed formula. Stamina is spent per actor from the tick's actual motion (StaminaUse); contacts wear equipment (ComponentWear).
- View per crew: `topSpeedMps`, `accelerationMps2`, `handling`, `coordination`, `actors` (Stamina of driver and horses), condition of frame, running gear and harness. Outcome `actors[].finalStamina` is the actual final Stamina.

## Implemented P4 (decisions and commands, ADR-0013)
- Schema 4 input: `crews[].plan` (`pace` 0..1, `risk` −3..+3) and `relationships[]` (`fromId`, `toId`, `affection`, `trust`, `respect`, each −3..+3; one per ordered pair; `invalid_plan`, `invalid_relationship`).
- `SessionPorts {policy, checks, formulas, catalog, options}`; a missing catalogue is `starterCatalog()`; an invalid one is `invalid_catalog` at create. `SessionOptions {trace, horseTemperature}`.
- Policies read `DecisionContext.driver` (the decision situation), `catalog`, `topSpeedMps` and `randomKey`; `CrewIntent` adds `actionId`, `controlFocus` and on request `alternatives`. Reference policies: UtilityPolicy (softmax), GreedyPolicy; ScriptedPolicy keeps its interface, but horse reactions now modulate every policy's target (P1–P3 scripted races changed accordingly).
- Horses react to each driver decision (catalogue horse actions, softmax in the core); the CrewDynamics formula gives the crew's target, a refused risky change and a bolt. Race states per actor change each tick (RaceStateUpdate).
- Player crews (`controlMode: player_driver`): `advance` stops with `waiting_for_input` in the middle of the tick whose decision is due; `pendingDecisions()` lists driver actions with availability, the failed requirement and the reference utility; `submit({crewId, kind: action, value})` answers; the next `advance` resumes at stage 2. Signals `submit({crewId, kind: signal, value: push|hold|careful|none})` reach any racing crew from the next tick that starts. `SubmitResult` carries the typed rejection and a message; a rejection changes nothing. A catalogue must have a driver action without requirements, so a decision always has an available choice. `commandJournal()` lists the commands that took effect, in tick order, with the tick they apply at (answers when accepted; signals when applied at the start of their tick, so a signal whose crew stopped racing first, or whose race ended, is not journalled; a tick's signals come before its answers); the journal does not record the policy, catalogue or seed; feeding it again gives the same race (signals before their tick starts, actions in the pause of their tick). `currentTick()` is the tick the next advance runs or resumes.
- Events `decision_taken` (`reason` = action ID, `actorId`), `horse_refused` (`reason` inward/outward), `horse_panicked`; event schema 2. `traces()` holds DecisionTrace records only with `options.trace`; the digest never includes them.
- View: per crew `player`, `actionId`, `signal`, `panic`, `controlFocus`; per actor `states` (fear, willToWin, excitement, pain) and `lastAction`.

## Implemented P5 (aggression, failures, injuries, ADR-0014)
- Catalogue: requirement `rival_beside`, situation key `rival_beside`, effects `cut_in`, `press`, `strike`; starter actions cut_in, press, strike. `DecisionContext.rivalBesideSide` (−1 inner, +1 outer), `CrewIntent.aggression {act, side}`; an aggression whose target is not alongside on that side is dropped.
- Checks: Aggression (press, strike land or are avoided), ComponentFailure, Injury (with the catalogue), FatalOutcome. Formulas: InjuryRisk, FatalityRisk, StrikeImpact. `SessionPorts.injuries` (missing: `starterInjuries()`; invalid: `invalid_injury`).
- Injuries and failures are resolved at the end of the tick (stage 7, before race states). A NaN risk or score counts as none, an infinite one as the largest. A death in a crew already out (DNF or incapacitated) makes its DNF reason `death`. An injury lowers capability (horse speed factor, handling factor) and adds pain; an incapacitating injury or a death stops the crew as debris.
- Signals add `withdraw` (DNF withdrawn at the next tick, no debris).
- Events (schema 3): `aggression` (reason cut, press, strike, press_avoided, strike_avoided; `otherCrewId` the target; `actorId` the driver), `component_failed` (reason frame, running_gear, harness), `injury_sustained` (reason injury ID, `actorId`), `actor_incapacitated`, `actor_died`, `crew_withdrawn`; `crew_wrecked` reasons add `component` and `injury`.
- DnfReason: wreck, component_failure, injury, death, withdrawn; statuses dnf, incapacitated, withdrawn; only finished crews have places.
- Outcome (schema 2): `actors[]` add `incapacitated`, `dead`; `injuries[]`, `deaths[]`, `equipment[]` (final conditions and the broken component); `dnfReason` for every crew that did not finish.
- View: per actor `injuries`, `incapacitated`, `dead`.

## Implemented P6 (replay, checkpoint, batch, fake world, ADR-0015)
- `replay.hpp`: `fingerprint()` of input, ruleset, action catalogue and injury catalogue; `replayJournal(session, journal, stop?)` (signals before their tick, answers in their pause; result: ok, digest, first rejected command, unanswered crew, unused commands); `runBatch(BatchRequest{input, rules, seeds, ports factory})` and `summarize()` (per crew starts, wins, podiums, finishes, DNF by reason, mean place and finish time; totals). A batch refuses player crews (`invalid_batch`).
- `ICrewPolicy::policyId()`, `IRaceChecks::checksId()` and `IRaceFormulas::formulasId()` name the ports and their settings; `RaceSession::settingsId()` adds the session options. `RaceSession::checkpoint()` (race ID, fingerprints, policy and settings IDs, tick, inTick, applied journal, pending signals, digest, pending digest; `checkpoint_schema_version = 1`) and `RaceSession::resume(input, rules, ports, checkpoint)`: re-runs the journal to the stop, restores the pending signals and requires the same digest and pending digest; any difference gives `checkpoint_mismatch` issues and no session. Also `inTick()`, `policy()`, `rules()`, `injuryCatalog()`.
- `race_world_fake` (outside the core): FakeWorld with snapshot, reserve, commit (idempotent by race ID; conflict, stale revision, rollback on an injected failure) and abort; see WORLD_INTEGRATION.md.
- CLI: `run --record F`, `run --stop-at T --checkpoint F`, `resume <input> --checkpoint F [--commands]` (a full journal may be given; the part the checkpoint holds is skipped), `replay <record>`, `batch <input> --seeds A..B|a,b,c [--out]` (plain decimal seeds, at most 100001).

## Owner answers 2026-12-22 (P3 questions)
- A crew that gets out of the way of a slide (SlideContact: no contact) pays with speed by the DodgeSpeed formula and the driver's effort; event `dodged` (crewId: the dodger, otherCrewId: the sliding crew).
- A horse's effort is measured against the crew's current, tired top speed (as before).
- The driver spends Stamina on the reins (more with more horses and speed), on manoeuvres (lane change attempts, aggression, dodges) and on fighting a slide; it never recovers during a race. Near zero the ExhaustionPenalty formula cuts top speed, acceleration, handling and coordination (baseline: ramps in below 5% of the driver's Stamina, full at zero); checks see `driverExhausted` at zero; the view shows it.
- Skills: about 15 for drivers and horses, some shared; the proposal is in SKILLS_PROPOSAL.md for the formula stage.

## Owner answers 2026-12-22 after the merge (ADR-0017)
- RaceStoppage check: when every crew still racing stands still and debris lies on the track (stub: for 5 s), the race completes as stopped: the crews still racing are DNF `race_stopped`, event `race_stopped` (reason crash) comes before `completed`, finished crews keep their places, and the outcome has `result: stopped_by_crash` (`finished` otherwise). A race in which every crew crashed or went out and nobody finished is `stopped_by_crash` too, with event `race_stopped` (reason all_out) before `completed` (owner, 2026-12-22); crews withdrawn by their owner count as gone out. Reasons of `race_stopped`: `crash` (RaceStoppage), `all_out` (nobody left and nobody finished). Outcome schema 3, event schema 5.
- The two-crews-into-one-lane scheme stays as it is (ADR-0010 steps).

## Owner answers 2026-12-22 (P4/P5 questions, ADR-0016)
- Horses may decide on their own when the driver has no decision: the HorseInitiative check (stub: fear 60 or excitement 80, once per 2 s) lets a horse pick a horse action; CrewDynamics recombines it with the driver's last wanted speed; event `horse_initiative` (reason: action ID, actorId: the horse). Horses never start a lane change on their own.
- The player chooses only the driver's actions (unchanged).
- Owner signals last until cancelled: another signal or `none` replaces them; `withdraw` acts once.
- Without the driver (incapacitated or dead) and with every horse fit, the crew becomes riderless (`crew_riderless`): no decisions, the RiderlessRun formula sets its speed, then it leaves the track (`crew_left_track`, reason riderless) with no debris, status incapacitated, DNF injury or death, no place; at the finish line it leaves instead of finishing. The driver's injury or death stays the DNF reason if the horses are later withdrawn or wrecked (a death in the crew always wins). No driver Stamina is spent and no exhaustion applies while riderless. View and CheckCrew: `riderless` (cleared when the crew is wrecked or withdrawn, kept after it leaves the track). Event schema 4 (`dodged`, `horse_initiative`, `crew_riderless`, `crew_left_track`).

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

States: ready/running/waiting_for_input/completed/faulted/aborted. Starting valid input establishes state; advance bounded by integer logical ticks, must stop at unresolved input. Zero/bad budget semantics to specify. No host clocks/timing. Outcome only when completed; no partial/made-up result on fault. Checkpoint/resume: implemented in P6 by re-simulation (see above).

## Command (target; P4 implements crew actions and signals, see above)
race ID, unique command ID, actor/crew ID, decisionPoint ID and/or target tick, action kind/target, semantic mode direct driver vs owner signal. Validate actor/control authority, availability, tick/point, shape, duplication. Rejected command produces error reason, no hidden effect. Accepted action is intent/signal, not guaranteed movement success. Log accepted commands in stable order and version. Input query does not mutate state.

## Query/view (target)
Explicit projection with clock/status, map progress, positions, public classification, eligible controls, authorized crew state. Debug view can include full hidden values and trace; do not expose in normal gameplay by default. UI interpolation not authoritative.

## Events (target)
Versioned fact with race/event IDs, tick/subtick, type, subject/related IDs, causality/incident IDs, structured payload. started, section_entered, decision_taken, horse_refused, pass_completed, contact, condition damage, injury_sustained, component_failure, actor_incapacitated, crew_withdrawn, finish_crossed, completed. Commands rejected belong to diagnostics/protocol, not necessarily world events. Event ordering and schema documented when implemented. Telemetry (sampled coordinates/values) and DecisionTrace (considered alternatives) separate and optional. No required outcome effects hidden in debug log.

## Outcome (target)
Version, race ID, input/ruleset/seed/digest, classification entries with statuses, valid time/place only when finished (tie/DNF rules explicit), reason for DNF, final Stamina per actor, local injury/death facts with incident identity, meaningful semantic events/aggregates. Equipment condition can be reported but does not become permanent degradation. Outcome is a completed fact/result for coordinated external application. It does not itself execute world commands or award XP/money.

## Errors, version and policy portability
Return typed reasons for malformed input, duplicate IDs, unsupported versions, invalid commands, session fault, incomplete outcome. No silent coercion/drop. distinguish invalid request from internal fault and sporting DNF. Version of external schema != ruleset behavior version. Future checkpoint/profile separately versioned. Explicit immutable inputs and controlled policy ports; if policy state exists it must be replayable. P0 contract uses stdlib value types, no serialization of C++ memory representations. Avoid prematurely locking unstable storage schema.
