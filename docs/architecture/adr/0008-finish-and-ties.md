# ADR 0008 — Finish, ties and the tick guard
Status: accepted-for-prototype
Date: 2026-12-21

## Context and evidence
RACE_DESIGN and ADR-0003 asked for crossing time inside a tick, explicit ties and a guard that is not a sporting time limit. Owner decision 2026-12-20: time inside the tick; under 1 ms difference = shared place; a crew that did not finish has no time.

## Decision
- Motion inside a tick is exact piecewise-constant acceleration (accelerate or brake toward the target, then hold). Crossing time of the line is solved from that motion and rounded to whole microseconds.
- A crew finishes when its completed laps reach `track.laps`. It stops on the line (speed 0) and leaves the track for blocking purposes from the next tick. On the tick it finishes, a follower sees only its real move up to the line.
- On its last lap a crew does not brake for turns beyond the finish line.
- `finishTieUs` must be at least 1 µs, so equal times always share a place.
- Places: sort by finish time, then crewId. A crew whose time is less than `finishTieUs` (1000) after the first crew of the current group shares that group's place; the next distinct place skips (1, 1, 3).
- Classification lists entries by place, then crewId; crews without a place come last.
- `maxTicks` is a computational guard: reaching it ends the session as `faulted` (reason `tick_guard`), never as DNF, and no outcome is produced.
- When a crew is held back in its lane during a tick, crossing times inside that tick use uniform speed over the tick (documented approximation).

## Alternatives
Tick-end crossing time (loses order inside a tick); chained ties (A-B and B-C under 1 ms makes A-C one group) rejected as unbounded.

## Consequences and ownership
RaceSession owns times and places; external rating reads the classification. DNF, withdrawal and incapacity arrive in P5 with their own reasons.

## Contract/version impact
Outcome schema 1 (`race-outcome`), event schema 1.

## Verification and open questions
Tests: analytic finish time within 1 µs, shared first place then third, a 0.6 ms gap shares a place while 1.2 ms does not (no chaining), a race ending on its last allowed tick completes, no braking for a turn after the line, no overlap with a crew on the tick it finishes, tick guard faults without outcome, dt 0.05 vs 0.1 s within 0.3 s. Open: contact on the finish line (P2).
