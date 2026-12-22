# Implementation roadmap

Start from P0, smallest testable increment. Phase docs introduce hypotheses, not pre-authorised changes to GDD. Each phase has acceptance criteria and explicitly deferred items.

| Phase | Work | Exit gate |
|---|---|---|
| P0 Contracts | Scope/ownership/DTO, IDs, errors, input validation, test fixture, build; propose clock/numeric model | Core-only build; input checks, documented assumptions. Review contract before P1 |
| P1 Functional minimal race | One static track, scripted intent, one-horse multiple crews, fixed ticks, position & speed, section / lap / finish, timeout/fault distinction, initial file adapter | Valid race finishes; ordering/time correct; replay under same build; no UE/DB |
| P2 Spatial competition | Discrete lanes (ADR-0007), lane changes, line length on bends, pass/obstacle/contact, loss of control, wrecks, narrow sections, concurrent resolution; decisions as stubbed check points (ADR-0010) | Controlled pass/contact, geometry properties, no entry traversal advantage, timestep sensitivity |
| P2D Decision rules | Rules behind every race check (ADR-0010): which actor parameters and coefficients each depends on, driver and horses separately (GDD §24); replayable rolls from keyed streams; the two-crews-into-one-lane scheme in detail | Each check's answer moves in the predicted direction with its parameters in controlled fixtures; replay unchanged; no session change needed |
| P3 Dynamic performance | Attr/skill/equipment formulas, Stamina use/effects, weak-link and load; small parameter sweep | Predicted directional sensitivity in controlled fixtures; not always maximum speed optimal |
| P4 Decisions | GDD hard requirements, primary/secondary factors, local horse intents, reference policies, events/trace, 2/4 horse crews, player driver/direct commands & staff signals | Live/autorace parity, explicit refused action, understandable causality, alternate policy |
| P5 Consequences | Damage of frame, running gear, harness; injury & local consequences, withdrawal, outcome facts | Injury affects current race; DNF and facts recoverable without telemetry; no repeated injury roll |
| P6 Inspect / integrate | JSON/JSON5 scenario adapter polish, batch, replay/checkpoint, Workbench or thin visualizer; fake world snapshot/reserve/commit adapter | pause/step/batch parity, replay/resume, idempotency and rollback tests |
| P7 Review | Candidate Lua policy adapter; replace policy, review extracted primitives and scale limits | No core change for compatible policy, documented lessons and boundaries for target framework |

## Presentation track (owner decision 2026-12-20, ADR-0005/0006)
Runs alongside P1–P6 instead of waiting for P6. Flutter is only the graphics backend; C++ stays the host.

| Stage | Work | Exit gate |
|---|---|---|
| V0 Contract | ADR-0005/0006, [race-presentation/1](../contracts/PRESENTATION.md), manifest and structure guard | Documents agreed; guard knows planned targets |
| V1 C++ presenter (done 2026-12-20) | race_presentation (DTO, IRacePresenter, NullPresenter), race-present-jsonl, scripted demo fixture, `race-cli present-demo` | Golden JSONL, stale revision dropped, unsupported version rejected; core-only build unchanged |
| V2 Dart protocol + prepare (done 2026-12-20) | viewer/packages: decoder, schematic track layout, tokens, glyph catalog, PreparedFrame | Dart reads the same fixture as the C++ golden test |
| V3 Glyphs and tokens (done 2026-12-20, style C «Арена», viewer/design) | Chariot, driver, obstacle, turning post, start/finish, badges in the wspinger symbol spec; colour tokens; preview check | Symbols pass the check script |
| V4 Flutter viewer (done 2026-12-20, Linux) | CustomPainter over PreparedFrame only, camera, play/pause/step, file source | Golden render tests; no physics in UI |
| V5 Live mode (done 2026-12-20; RaceSession snapshots since V6) | Viewer runs race-cli and reads stdout; snapshots come from RaceSession, events become effects | Same outcome with NullPresenter and JsonlPresenter |
| V6 Growth (done locally 2026-12-22 on top of S0–P6) | Track geometry from TrackModel (P2), lateral and contacts, debug overlay; `race-cli present`, SessionProjection | Replacement backend can replay the same recording |

Do not assume all P0 open questions solved by scaffolding. Detailed action catalog, physical parameters, injury math, numeric profile, tie/swept ordering and canonical digest need specs/tests as introduced. No generic Formula/Trigger framework in P0. Use named pure C++ calculations and local staged reactions until actual reusable requirement is demonstrated.

## Next practical tickets (P0 → P1) — done 2026-12-21
- [x] Agree on minimal public profile; decide units, IDs, ruleset/version, track constraints and exact start grid (ADR-0007, schema 2).
- [x] Specify position/reference distance and crossing/finish timing, numerical tolerance (ADR-0007, ADR-0008).
- [x] Add RaceSession lifecycle and immutable validated input; scripted policy (no NPC psychology yet).
- [x] Write deterministic one-horse straight and track loops before broader dynamics.
- [x] Add one filesystem scenario adapter with version validation; keep parser outside core (race_json).
- [x] Add structured events/outcome, timeout faults, tick budget test; report actual evidence (BASELINE_REPORT).

## Next practical tickets (P2) — done locally 2026-12-21
- [x] Lane change attempt: free window on the target lane, duration from the ruleset; the outcome is the LaneChangeAttempt check (stub until P2D).
- [x] Four contact kinds: change into an occupied slot, two crews into the same lane, catch-up in lane, wreck blocking one or more lanes; consequences and incident IDs.
- [x] Narrow sections close outer lanes; crews change lanes before entry, or stop and wait; late reaction wrecks.
- [x] Scripted lane-change plans; events lane_change_started/completed/failed, contact, control_lost/regained, crew_wrecked.
- [x] Every decision on the track as a named check point with a stub (ADR-0010).

## Next practical tickets (P3) — done locally 2026-12-21
- [x] Schema 3: attributes, skills, traits, component types (ADR-0012).
- [x] Crew capability from horses (weak link, fatigue), driver and equipment; corner limit with handling.
- [x] Stamina from actual load; equipment wear from contacts; view and outcome report both.
- [x] Directional tests, managed pace beats flat out on a long run, weak-link team test, seed series.

## Next practical tickets (P4) — done locally 2026-12-21
- [x] Action catalogue as data, GDD utility, requirements, validation; catalogue file and starter catalogue (ADR-0013).
- [x] UtilityPolicy and GreedyPolicy through the policy port; ScriptedPolicy unchanged.
- [x] Horse reactions and the CrewDynamics formula; race states with start and update formulas.
- [x] Schema 4: race plans and relationships.
- [x] Player commands with waiting_for_input, typed rejections, owner signals, command journal, `race-cli play` and `run --commands`.
- [x] Events decision_taken, horse_refused, horse_panicked; DecisionTrace outside the digest.
- [x] Autorace parity, rejected command without effect, policy swap, trace on/off tests.

## Next practical tickets (P5) — done locally 2026-12-21
- [x] Aggression actions cut_in, press, strike with the Aggression check and StrikeImpact (ADR-0014).
- [x] Component failures (ComponentFailure check) as DNF with debris.
- [x] Injury catalogue, InjuryRisk formula and Injury check; capability and pain effects; incapacitation.
- [x] Death by a chain of factors (FatalityRisk formula, FatalOutcome check).
- [x] DNF rules (wreck, component failure, injury, death, withdrawal) and outcome facts (injuries, deaths, equipment).

## Next practical tickets (P6) — done locally 2026-12-22
- [x] Fingerprints of input, ruleset and catalogues; policy IDs (ADR-0015).
- [x] One journal replay for the CLI, records and resume; replay record file with its digest (`race-cli replay`).
- [x] Checkpoint and resume by re-simulation, between ticks and inside a pause; refusals for any difference (`race-cli run --stop-at --checkpoint`, `race-cli resume`).
- [x] Batch over seeds with a per-crew summary (`race-cli batch`); parity with single runs.
- [x] Fake world: snapshot, reserve, commit (idempotent, conflict, stale revision, rollback), abort.
- [ ] Workbench or thin visualizer: the visualization branch (viewer) waits for the merge; JSON5 input stays a comment-tolerant JSON stand-in.

## Next practical tickets (P2D, decision rules)
- [ ] Owner: refine the two-crews-into-one-lane scheme (driver and horse checks, contest).
- [ ] For each check point: list the actor parameters and coefficients; replayable rolls (ADR-0009 domains).
- [ ] Implement IRaceChecks from parameters; keep StubRaceChecks for tests.
- [ ] Feed RaceSession snapshots into the presentation boundary (IRacePresenter) once that branch lands.
