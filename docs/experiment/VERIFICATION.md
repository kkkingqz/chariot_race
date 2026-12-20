# Verification plan

Status: roadmap; only P0 C++ tests exist in starter. Test numeric assertions need exact agreed formula; use properties, tolerances and controlled cases, not a single preferred outcome.

## P0 implemented tests
- valid category 1/2/4; unique IDs and complete driver/horses roles; exact category count and consistency;
- duplicate crew, reused actor, invalid role, ID, malformed ruleset/version, invalid grid;
- non-finite Stamina/length and out-of-range inputs; invalid track/tick/guard/equipment.
See tests/contracts_test.cpp for exact cases. Fixtures demonstrate local validation, not realistic race data.

## Proposed acceptance suites
| Suite | Scenario / expected property |
|---|---|
| Movement | One crew straight; compare analytically predicted crossing for controlled speed/acceleration. Lap wrap and section crossing. Finish within tick |
| Competition | Constant-speed inner vs outer path; lane change time, narrow section, pass without contact, swept contact |
| Ordering | Permute input arrays while keeping unique IDs/grid; identical semantic result. Multi-contact, tie/finish cases explicit |
| Stamina | Load increase reduces Stamina predictably; no negative/nonfinite state. Different tick budget and telemetry frequency same effect |
| Teams | One weak member reduces coordination vs matched team; 2/4 examples; horse refusal is a choice, not guaranteed collision |
| Decisions | Hard gate blocks action, pure policy input, utility factors/trace, signal vs driver command distinction, scripted controllable intent |
| Outcomes | Equipment failure, immediate incapacitation/injury effect, DNF without invented finish; typed facts sufficient without raw telemetry |
| Mode parity | Feed same accepted choices in headless/interactive, different pauses/chunks/debug; equivalent result |
| Replay | Same pinned input/version/seed/commands replay; checkpoint resume; reject incompatible checkpoint |
| Integration | In-memory world: snapshot/reserve/commit. Repeated result exactly once, stale revision and failure rollback, race not directly editing world |

## Statistical experiments
Vary seeds and one input at a time; compare distributions of places/times, fatigue, energy-vs-speed tradeoff, contact/DNF/injury, effect of skills, coordination. Use rare outcomes and confidence/report sample size, not unqualified single-run claims. Test deterministic cases separately from balance. Sensitivity to dt and path geometry; performance race throughput and memory (with/without trace). Define budgets after measuring baseline/hardware; log toolchain, ruleset, hardware and scenario. GDD does not fix physical targets.

## Integration test doubles
Fake world owns Character states, revision, reservation and result-applied table. Create input snapshot, run local race, fail a staged result commit, verify all world fields unchanged; repeat completed commit without duplicated rewards/fatigue. Test no external direct state access in RaceSession. Domain events vs telemetry separated.

## Definition of done
- Actual commands executed and evidence captured.
- Meets stage-specific acceptance, architecture invariants, negative tests.
- Reproducibility scope disclosed.
- Open assumptions documented, no fake result status.
- Core-only build and public contract updated.
