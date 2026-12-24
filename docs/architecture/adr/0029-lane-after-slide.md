# ADR 0029 — A taken lane after a slide: fall in behind, or a contact
Status: accepted-for-prototype
Date: 2026-12-24

## Context and evidence
Owner, 2026-12-21: after a slide the crew stays where it slid. What happens when that slot is taken stayed open (plan thread, 2026-12-22; temporary rule since H1, ADR-0023: the crew stayed out of control and looked again every `decisionRetryUs`, holding only the lane it slid into). Asked with five variants on 2026-12-24 (wait as now; brake and fall in behind; a contact; thrown one lane further; the second and third together), the owner chose «2 и 3 вместе»: with room to brake the crew falls in behind the crew in the lane, too close it is a contact.

## Decision
- **Check point RegainBlocked** (checks.hpp; a named decision with a stub, owner 2026-12-21): asked when control returns and the lane RegainLane chose is taken. It sees the crew, the crew (or debris) in the way, the lane, how far the other's front leads this crew's front (`leadMeters`, negative when behind), the overlap, both speeds. Answers `fallBehind` or `contact`. Stub: fall behind when the other leads by at least `fallBehindMinLeadMeters` (1 m), else a contact.
- **Formula FallBehindSpeed** (formulas.hpp; a named formula, owner 2026-12-21): the speed a crew falling behind brakes to. Baseline: `fallBehindMarginMps` (1 m/s) slower than the crew in the way, never faster than now, at least 0 (behind debris it stops).
- **Session**: on a taken lane the crew stays out of control and holds only the lane it slid into (as before). `fallBehind`: its target speed is capped by FallBehindSpeed, and it looks again every tick; once the slot is clear it settles there and control returns (`control_regained`). `contact`: a contact between the two (side; with debris an obstacle contact) in the incident of the slide, with the usual consequences (speed, injuries, wear, a loss of control of the other); the crew looks again after `decisionRetryUs`, and from then on always falls behind that crew, so one slide makes at most one such contact with it. A crew only waiting for a slot is not asked ControlRecovery again (its recovery is already decided).
- Tuning of the check and the formula belongs to the formula stage (owner, 2026-12-21).

## Alternatives
Waiting out of control (the temporary rule): a crew could run long without control. Always a contact: no room to avoid it. Thrown one lane further: a second slide the owner did not ask for.

## Contract/version impact
New check `regainBlocked` and formula `fallBehindSpeed` on the ports (the stub's settings and the baseline formula settings change their IDs). Files, protocols and events unchanged. Races where no crew regained into a taken lane are unchanged (the CTest digests and the recorded game transcripts are the same).

## Verification
tests/session_test.cpp `regainBlockedLane()`: a crew sliding beside another and regaining into that lane is asked RegainBlocked with the overlap and the lane; with contacts forced, each is the crew's with the one in the way, in the slide's incident, and a crew asks at most once per crew in the way; with falling behind forced, the crew regains control later and the recovery roll is not repeated; every race completes; the stub's three cases and the formula's (slower by the margin, never faster, stops behind a slow one). CTest 70/70 with unchanged digests.
