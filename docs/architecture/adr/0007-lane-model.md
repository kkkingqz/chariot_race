# ADR 0007 — Lane model
Status: accepted-for-prototype
Date: 2026-12-21

## Context and evidence
RACE_DESIGN left position and lateral representation open (STATUS "Do next" 2). Owner decision 2026-12-20: track width is not used in calculations; a track has N lanes (default 4, configurable); a crew drives in its lane or tries to change to a neighbouring lane and may fail; on a turn the lane closer to the centre is shorter; if there are more crews than lanes, the start grid has rows as in real races.

## Decision
- Lanes are discrete lines numbered from 0 (innermost). `TrackDefinition::laneCount` = lanes of the track; `TrackSection::laneCount` = lanes open in that section (inner lanes first), so a narrow section closes outer lanes.
- A turn has `innerRadiusMeters` (lane 0) and `laneSpacingMeters`. Lane i length on a turn = `lengthMeters × (R0 + i·spacing) / R0`; straights and other kinds have equal lane lengths. Spacing is geometry for length and corner speed only, never width for collisions.
- Corner speed limit on lane i: `sqrt(cornerLateralAccel × R(i))`. Inner lane: shorter path, lower limit.
- Crew position = (completed laps, section index, fraction 0..1 of the section along its own lane, lane). Fraction keeps meaning across lanes, so a future lane change keeps it. Race order compares (lap, section, fraction). `progressMeters` for views is the same fraction on lane 0.
- All lanes cross the start/finish line at the start of section 0.
- Start grid: `CrewEntry::startRow` (0 = front) and `startLane`. Row r stands `r × (crewLength + startRowGap)` behind the line, measured along its own lane, at lap −1. The draw for slots is done outside the core.
- In lane, a crew cannot move into the crew ahead: its front stays `followGap` behind that crew's rear (ruleset). Without a lane change (P1) it slows to the leader's speed and is marked blocked. Contacts arrive in P2.

## Alternatives
Continuous lateral meters with track width (rejected by owner); lane index without per-lane lengths (loses the inner-lane trade-off); per-lane length tables in content (kept possible in the adapter, but radius is less error-prone).

## Consequences and ownership
TrackModel (pure) owns lane lengths and limits; RaceSession owns lane and fraction. The presentation protocol's `lateralMeters` becomes derived (lane × spacing for drawing); an optional lane field there is the viewer thread's change.

## Contract/version impact
Input schema 2 (additive over schema 1). Schema 1 inputs still validate and run with equal lane lengths; schema 2 fields (track lane count, turn geometry, start rows) are rejected in schema 1 and ignored by the track model. Schema 2 remains a draft until P4; only additive changes before then.

## Verification and open questions
Tests: lane lengths and limits, inner lane wins at equal pace, grid rows behind the line, no overlap in lane, permutation invariance. Open: stagger start (default no), whether narrow sections close lanes (default yes, enforced from P2 when lane changes exist).
