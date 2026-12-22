# ADR 0016 — Horses' own decisions, riderless crews, signals until cancelled
Status: accepted-for-prototype
Date: 2026-12-22

## Context and evidence
Owner answers of 2026-12-22 to the questions left open by P4 (ADR-0013) and P5 (ADR-0014):
1. Do horses act only when the driver decides? "No: they may have their own decisions at moments when the driver has none."
2. Does the player choose only the driver's actions? "Yes" (already so: `horse_action` rejection).
3. How long does an owner signal last? Options were offered; the owner chose "until cancelled".
4. Do horses run on without the driver? "They run for a short while and leave the track."
Owner rules of 2026-12-21 still apply: every decision is a named check with a stub (ADR-0010), every behaviour number a named formula with simple baseline behaviour (ADR-0011); tuning comes later (P2D).

## Decision
- **HorseInitiative check** (IRaceChecks): at stage 2, for every racing crew in control whose driver did not decide this tick, each horse that is not incapacitated is asked whether it decides on its own now. The context holds the horse's fear, excitement, pain, Stamina share, how close the nearest rival is, whether a hazard is ahead and the time since this horse last decided (with the driver or on its own). Stub: from fear 60 or excitement 80, at most once per 2 s. A horse that decides picks a horse action of the catalogue by softmax (keyed stream: seed, domain `horseInitiative` = 6, horse, the horse's own decision count), emits `horse_initiative` (reason: the action ID, actorId: the horse), and the CrewDynamics formula recombines the driver's last wanted speed with every horse's latest reaction (no lane change is started or refused). Each horse keeps its latest reaction; the driver's decisions also update it. Nothing of this runs during a pause for player input.
- **RiderlessRun formula** (IRaceFormulas): when the driver is incapacitated or dies and no horse is incapacitated, the crew becomes riderless (`crew_riderless`, reason injury or death, actorId: the driver) instead of stopping as debris. It keeps its lane (a change in progress completes), takes no decisions (a player crew is never asked), and runs at the formula's target speed: baseline settles from the speed at the loss toward 0.75 of the crew's top speed over 2 s. After 5 s plus 0.04 s per point of the horses' mean fear it leaves the track (`crew_left_track`, reason riderless): status incapacitated, DNF injury (death if the driver died), no debris, no place. Reaching the finish line riderless also takes it off the track there; it does not finish. A riderless crew can still be touched and wrecked; a horse incapacitated in it stops it as debris. The driver's injury or death stays its DNF reason when it is later wrecked or withdrawn by the owner (a death always wins). Nobody holds the reins: no driver Stamina is spent, no exhaustion penalty applies, and a dodge costs speed but no driver effort. If the driver goes out during a slide, the slide finishes first (control-loss speed, RegainLane may still move it to a lane), then the riderless run goes on. A crew that left the track is out of every later contact and harm.
- **Owner signals last until cancelled** (unchanged behaviour, now a decision): a signal stays the crew's signal until the owner sends another one or `none`; `withdraw` acts once.

## Alternatives
Horse decisions every tick: noisy and costly, and it would drown the driver's decisions; a check with a gap keeps them rare until the rules are tuned. Riderless horses as debris (P5 behaviour): the owner rejected it. A riderless crew allowed to finish: the owner said they leave the track.

## Consequences and ownership
P2D tunes HorseInitiative (temperament, fear, crowd, rivals) and RiderlessRun (how long, how fast) without touching the session. The view shows `riderless`.

## Contract/version impact
IRaceChecks gains `horseInitiative`; IRaceFormulas gains `riderlessRun`; StubCheckSettings and FormulaSettings gain their settings (and the settings IDs of ADR-0015 include them); RngDomain `horseInitiative = 6`; events schema 4: `horse_initiative`, `crew_riderless`, `crew_left_track` (and `dodged`, added with the P3 answers); CrewView and CheckCrew `riderless`. The digest covers the new state, so digests of earlier runs change (`run-demo` dd27f7b455105987).

## Verification
tests/incidents_test.cpp: horses decide between the driver's decisions, never in a tick the driver decided, with the stub's gap, never starting a lane change, identically in any chunking, and calm horses leave decisions to the driver; a knocked-out driver leaves the horses riderless, they run on at the formula's pace, leave the track without debris, are DNF injury without place, leave at the line instead of finishing, and a riderless player crew is never asked; the injury-wreck footprint test now incapacitates horses so the crew still becomes debris.
