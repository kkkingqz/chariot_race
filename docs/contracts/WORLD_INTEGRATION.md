# World integration contract (target and fake-world experiment)

Not implemented in P0. Purpose: design integration before requiring world runtime, DB or UE.

```text
world owner queries -> validated projections -> RaceInput
reservation+versions                              |
                                       RaceSession (local)
                                          |         |
                                   live RaceView    completed RaceOutcome
                                          |         |
                                       presenter    world commit coordinator
                                                    |
                                  staged commands to respective owners
                                      + result-applied + durable facts
```

## Preparation
RaceDay owner validates calendar, eligibility, lineup lock/replacements, staff, distinct participants across races. World snapshot builder reads Character, relevant Relationships/Desires, Equipment/content, RacePlan; it records source revisions and race ID; handles existing effects and max/current Stamina. Reservation protects conflicting edits while race active, or revision validation detects conflicts. Do not query world in each physics tick. True race-relevant data may enter engine; presentation/knowledge scope restricts exposure.

## Local lifetime
Only RaceSession writes local state. Local injury and incapacitation immediately affect same race; no new random roll at application. Other world mechanics cannot consume live events to write persistent consequences early; observers can display them. Abort/fault releases reservation via external coordinator according to future rules and does not masquerade as success.

## Commit
- Validate completed outcome, compatible input/ruleset/result identity and matched revisions/reservation.
- Idempotency by race ID plus matched result digest/version. Duplicate same result is no-op; conflicting result under same ID is an error.
- Stage typed commands to Character/Injury (final absolute Stamina/health, effects, death), Rating, Economy, Relationships, Knowledge, Memory/History/PublicStory as appropriate.
- Atomic application of critical updates, record result-applied and durable events/outbox, then publish according to explicit future transaction policy. Never half-update money and Stamina on failure. In live UI no permanent world writes before commit.
- Character/injury ownership persists; temporary component condition does not. Formula for treatment, XP, ratings, relationship consequences stays with their owning mechanics/integrations.
- Errors: stale revision, reservation missing, invalid result, conflict, downstream failure; no partial state or duplicate reward.
- Never silently retry with new seed to resolve a stale result. Coordinator decides whether re-run/new ID, cancel or reconcile under explicit rules.

## Future module layout
world_race_input / race_characters / race_injury / race_relationships / race_rating / race_economy / race_knowledge / race_history / race_presentation. Each has contract tests independent of unrelated mechanics. World coordinator owns orchestration and atomic commit strategy. DuckDB later implements appropriate world storage and transaction semantics; local race remains C++.

## P6 experiment fake world
In-memory data, no DB or full school. Test snapshot, reservation, run, apply, repeated delivery, stale version, synthetic downstream exception/rollback, abort; inspect actual applied revision and result-applied registry. Test UI event handling independently. This demonstrates future integration semantics without claiming general DB transaction architecture is solved.

Implemented (P6, ADR-0015): `race_world_fake` (include/chariot/world_fake/world.hpp). `snapshot(raceDay)` builds the race input from characters at their revisions (an unknown or dead character fails); `reserve(raceId, snapshot)` fails on a stale revision or a character reserved by another race; `commit(raceId, outcome)` is idempotent by race ID (the same outcome again is a no-op, a different one is a conflict), checks the reservation and revisions and that every actor, injury and death names a character of the snapshot, stages stamina, deaths, injuries, rating points (10/6/4/3/2/1 to the driver) and history on a copy and swaps it in; `failNextCommitAt("characters"|"rating"|"history")` injects a failure into the next commit call (spent by that call even when it returns earlier) that rolls everything back and keeps the reservation; `abort(raceId)` releases it. Tests: tests/integration_test.cpp.
