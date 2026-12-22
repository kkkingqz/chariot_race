# ADR 0011 — Behaviour formulas
Status: accepted-for-prototype
Date: 2026-12-21

## Context and evidence
Owner decision 2026-12-21: speed without control "falls by a configurable formula"; like decisions (ADR-0010), wherever behaviour has to be set there is a separate formula object with a comment, with simple behaviour chosen for now; tuning the formulas is a separate later stage. P3 adds many such numbers (derived speed, acceleration, handling, Stamina use, coordination).

## Decision
- `include/chariot/race/formulas.hpp` names each formula as an input struct and a function of the port `IRaceFormulas`, each with a comment on what it describes. P2 formulas: ContactSeverity, ContactSpeed, ControlLossSpeed, LaneChangeSetbackSpeed. Later stages add theirs to the same port.
- `BaselineFormulas` is the default: simple shapes (shares, differences) with their numbers in `FormulaSettings`. These are placeholders, not balance.
- The session clamps every formula result to a safe range (no speed gain from a contact or a setback, nothing negative or non-finite).
- The Ruleset keeps only physical constants (rates, lengths, gaps, durations, thresholds). The contact and setback shares moved out of it into `FormulaSettings`.
- Ports are passed together in `SessionPorts {policy, checks, formulas}`; missing checks and formulas mean the stub and the baseline.

## Alternatives
Ruleset numbers used inline in the session (the P2 draft): hides behaviour in the engine and mixes balance with physics. A generic expression language: not needed yet (ROADMAP warns against an early formula framework); named C++ functions are enough.

## Consequences and ownership
The formula-tuning stage replaces `BaselineFormulas` or its settings without touching the session. Formula settings are not yet loaded from files; a later stage adds them to the content files.

## Contract/version impact
Public API: `formulas.hpp`, `SessionPorts`, `RaceSession::create(input, rules, ports)`. Ruleset fields removed: laneChangeFailSpeedFactor, sideContactSeverityMps, contactSpeedFactorHitter, contactSpeedFactorHit, controlLossSpeedFactor.

P4 (ADR-0013) adds RaceStateStart, RaceStateUpdate and CrewDynamics to the same port; P5 (ADR-0014) adds InjuryRisk, FatalityRisk and StrikeImpact; the owner's answers of 2026-12-22 add ExhaustionPenalty and DodgeSpeed and a driver branch of StaminaUse (reins, manoeuvres, slides).

## Verification and open questions
Tests: a different ControlLossSpeed setting changes how far a crew without control slows; all earlier scenarios unchanged with the baseline.
