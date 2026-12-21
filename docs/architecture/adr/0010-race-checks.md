# ADR 0010 — Decision and check points on the track
Status: accepted-for-prototype
Date: 2026-12-21

## Context and evidence
P2 brings lane changes, contacts, loss of control, wrecks and narrow sections. Many of these moments need a decision or a roll of chance: does a lane change work, does a forced entry touch the crew alongside, does a driver see the other crew moving into the same lane, who gets the lane, does a contact cost control, does a driver react in time. GDD §24 wants every on-track decision to depend on coefficients from the actor's parameters (driver and horses separately).

Owner decisions 2026-12-21:
- Two crews changing into one lane at once: checks and decisions happen for both crews, separately for horses and drivers (notices the other's move, how much it wants the lane, how it rates its own technique, attitude to the rival, other checks). If both go on, technique and speed are compared, with an advantage to the crew ahead.
- A crew that does not get out of a closing lane in time wrecks at the narrowing.
- A slide into a lane where a crew runs alongside is a decision too (SlideContact); after regaining control a crew stays in the lane it slid into; speed without control is a formula (ADR-0011).
- For now decisions are laid down architecturally only: every place that needs a decision is a named object with a comment on the essence of the event and a stub. The decision rules and what they depend on are a separate later stage.

## Decision
- `include/chariot/race/checks.hpp` names every check point as a context struct and an answer struct: LaneChangeAttempt, ForcedSideEntry, MergeNotice, MergeChoice, MergeCrewAction, MergeContest, MergePullback, NarrowingApproach, ObstacleNotice, SlideContact, ControlLoss, ControlRecovery, RegainLane. Each carries a comment on what the moment is and what a real rule is meant to weigh.
- The session asks them through one port, `IRaceChecks`, and only applies the answers. It holds no probabilities of its own. MergeNotice and MergeChoice are asked separately for the driver and the horses (`CrewActor`).
- Contexts carry a `CheckFrame` (race seed, tick, time, incident ID) and the crews involved, so a real rule can roll replayable chances from keyed streams (ADR-0009) without new plumbing.
- `StubRaceChecks` is the default: fixed deterministic answers, no randomness and no crew attributes, tunable through `StubCheckSettings` for tests. Its defaults keep a race flowing: changes succeed, forced entries touch, nobody notices a merge, the crew ahead wins a contest (level: faster, then lower crewId), the pullback touches, narrowings and debris are noticed, a slide touches, control is lost from 6 m/s of contact severity for 2 s (sliding outward if open), and recovery wrecks from 10 m/s.
- `RaceSession::create` takes an optional `shared_ptr<const IRaceChecks>`; null means the stub.
- The ruleset keeps only physics and timing (durations, speed factors, severity terms, debris length, lookahead). Chance fields added during P2 drafting were removed from `Ruleset`, `baseline.json` and the JSON adapter.
- Lane-change wishes and target pace stay with the crew policy (`ICrewPolicy`). Checks cover what happens once a manoeuvre or an incident is under way.

## Alternatives
Ruleset chances with neutral values (the first P2 draft): rejected by the owner, it fixes numbers before the decision rules are designed. Calling crew policies for these moments: mixes intent with outcome and gives no place for the horses' side.

## Consequences and ownership
The decision-rules stage implements `IRaceChecks` from actor parameters and coefficients, without touching the session. Replay requires an implementation to be a pure function of its check. Checks that are asked once per crew and object (ObstacleNotice, NarrowingApproach) keep their answers in the session state and in the digest.

## Contract/version impact
Public API: new header `checks.hpp`, optional argument of `RaceSession::create`. Ruleset fields removed (no file in main used them yet). Input schema unchanged.

P5 (ADR-0014) adds Aggression, ComponentFailure, Injury and FatalOutcome.

## Verification and open questions
Tests: each stub answer asked directly; a recording implementation shows which check points a merge, a forced entry, a loss of control and a recovery ask; each mechanic is reached by changing one stub answer (failed change, back-off, yield, clean pullback, blind to debris, late for a narrowing, regain or wreck). Open, for the decision-rules stage: actor parameters and coefficients per check, horse obedience in MergeCrewAction, the merge scheme details the owner wants to refine.
