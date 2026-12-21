# ADR 0012 — Actors, equipment and crew performance
Status: accepted-for-prototype
Date: 2026-12-21

## Context and evidence
P3 (ROADMAP) brings attribute, skill and equipment effects, Stamina use and 2/4-horse crews with a weak link. The plan of 2026-12-20 lists per character strength, agility, endurance; temperament, intelligence, pride, will; GDD skills; traits; components frame, running gear and harness with 3–4 parameters each, numbers provisional. Owner decision 2026-12-21: behaviour numbers are named formulas with simple behaviour now, tuned in a later stage (ADR-0011).

## Decision
- Input schema 3 (additive): `CharacterSnapshot.attributes` (seven attributes, 1..6, 3 = average), `skills` (skill ID -> 1..6, a missing skill counts as average 3), `traits` (IDs); `RaceInput.componentTypes` (typeId, kind frame/running_gear/harness, named numeric parameters). Crews' component type IDs must exist and be of the right kind. Before schema 3 every character counts as average and equipment as baseline.
- Five P3 formulas join IRaceFormulas: HorseCapability, CrewCapability, CornerSpeed, StaminaUse, ComponentWear (baseline shapes in formulas.hpp). New ruleset field `horseTopSpeedMps` (15.5) is the average fresh horse's top speed, kept below the hard guard `maxSpeedMps` (18) so that better horses can be faster; `accelerationMps2` is the average fresh horse's acceleration. Component parameters have a known list with ranges per kind (validate.hpp `componentParameterCatalogue`); unknown names are errors. Stamina is in absolute world units, 100 being a typical maximum.
- Each tick starts by computing each racing crew's capability from the actors' state at that moment; the crew's target speed is capped by its top speed, its acceleration is the crew's, and corner limits use its handling.
- Stamina is spent per actor from the tick's actual motion (distance, speeds), never from the number of ticks or snapshots; it never goes below zero. Component condition falls only through contacts in P3 (failures are P5).
- The view shows per crew the capability, each actor's Stamina and the components' condition; the outcome reports each actor's final Stamina.
- Formula inputs point to the session's profiles (no copies per call); the session clamps every answer and keeps the last good value on a non-finite one.
- Not yet read by the baseline: StaminaUseInput.horsesInCrew, CrewCapabilityInput.horseProfiles; driver Stamina is spent but changes nothing yet (P4 decisions may use it).

## Alternatives
Average of horses (rejected by the proposal: a weak link must matter). Stamina per tick count (rejected: depends on dt and polling). Component types inline in each crew (duplicates content).

## Consequences and ownership
Formula tuning, skill and trait catalogues, and loading formula settings from files are later stages. Relationships and race states (Pain, Fear, WillToWin, Excitement) arrive with decisions in P4.

## Contract/version impact
Input schema 3 (max supported 3). Validation issue codes `invalid_attribute`, `invalid_component`, `unknown_component_type`. View and outcome fields added; outcome schema unchanged (finalStamina now moves).

## Verification and open questions
Tests: stronger horses sprint faster; higher endurance spends less; a managed pace with a final push beats flat out on a 2,200 m run; one weak horse holds back a team of higher mean; driving skill raises coordination and handling; a heavier frame is slower off the line; contacts wear both crews' equipment and worn equipment lowers capability; every actor spends Stamina and the outcome reports it; a series over horse strength 1..6 never gets slower. Seeds change nothing yet (the stub checks roll no dice), so no seed series is claimed. Open: GDD skill list (only `driving` is read now), trait effects (P4), horse coordination from relationships (P4); owner questions after the P3 review (regaining into a taken lane, what a dodge costs, the Stamina scale, effort against fresh or tired top speed, driver Stamina, recovery while waiting, skills on horses).
