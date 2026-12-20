# Implementation roadmap

Start from P0, smallest testable increment. Phase docs introduce hypotheses, not pre-authorised changes to GDD. Each phase has acceptance criteria and explicitly deferred items.

| Phase | Work | Exit gate |
|---|---|---|
| P0 Contracts | Scope/ownership/DTO, IDs, errors, input validation, test fixture, build; propose clock/numeric model | Core-only build; input checks, documented assumptions. Review contract before P1 |
| P1 Functional minimal race | One static track, scripted intent, one-horse multiple crews, fixed ticks, position & speed, section / lap / finish, timeout/fault distinction, initial file adapter | Valid race finishes; ordering/time correct; replay under same build; no UE/DB |
| P2 Spatial competition | Lateral movement, widths and line length on bends, pass/obstacle/contact via swept movement, concurrent resolution | Controlled pass/contact, geometry properties, no entry traversal advantage, timestep sensitivity |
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
| V5 Live mode (done 2026-12-20 for the scripted demo; RaceSession part waits for P1) | Viewer runs race-cli and reads stdout; after P1 snapshots come from RaceSession, events become effects | Same outcome with NullPresenter and JsonlPresenter |
| V6 Growth | Track geometry from TrackModel (P2), lateral and contacts, debug overlay | Replacement backend can replay the same recording |

Do not assume all P0 open questions solved by scaffolding. Detailed action catalog, physical parameters, injury math, numeric profile, tie/swept ordering and canonical digest need specs/tests as introduced. No generic Formula/Trigger framework in P0. Use named pure C++ calculations and local staged reactions until actual reusable requirement is demonstrated.

## Next practical tickets (P0 → P1)
- [ ] Agree on minimal public profile; decide units, IDs, ruleset/version, track constraints and exact start grid.
- [ ] Specify position/reference distance and crossing/finish timing, numerical tolerance.
- [ ] Add RaceSession lifecycle and immutable validated input; scripted policy (no NPC psychology yet).
- [ ] Write deterministic one-horse straight and track loops before broader dynamics.
- [ ] Add one filesystem scenario adapter with version validation; keep parser outside core.
- [ ] Add structured events/outcome, timeout faults, tick budget test; report actual evidence.
