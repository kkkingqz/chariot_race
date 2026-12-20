# Experiment charter — what we are proving

## Problem
A large game is hard to reason about when several systems silently share state, time and rules. Use an actual chariot race to verify proposed modular architecture before implementing the complete school or grand strategy.

## Hypotheses and experiments
| ID | Hypothesis | Evidence required |
|---|---|---|
| H1 | Domain can execute without global world, DB, UE | Core-only build, valid fixture, full race from CLI once P1–P5 complete |
| H2 | Explicit contracts avoid copying entire world | Input projection sufficient for race, data ownership map, fake world adapter |
| H3 | Layered time supports nested simulation | Fixed logical ticks, section decisions, pause/resume same outcome |
| H4 | Headless/live same engine | Same input/accepted commands and ruleset → equivalent canonical results independent of host |
| H5 | Decision and resolution are replaceable/inspectable | Alternate policy, trace and physically resolved outcome; no mutation of core by policy |
| H6 | Determinism and causality are testable | Replay, state digest, checkpoint/resume, no telemetry-induced differences |
| H7 | Integration can be verified alone | External fake-world apply result once; stale/failed commit no partial writes |
| H8 | Generic building blocks can be extracted without contaminating domain | ADR: actual reusable contracts/algorithms, second consumer or demonstrated rationale |

A successful first experiment requires evidence for H1–H7, and a reasoned retrospective for H8. P0 alone verifies only initial contract/build isolation, not all hypotheses.

## Not claimed
No performance/accuracy target claimed for real ancient racing; gameplay physics needs calibration. This does not verify scaling of DuckDB, generic SQL triggers, network logistics or huge simulation. No evidence yet on cross-platform bitwise identity; exact rules and numeric profile are open. No assertion of current UE or Lua integration.

## Inputs and outputs
Input definition, fixture, stable IDs, seed, ruleset versions, command log. Outputs: outcome and facts, optionally telemetry and decision traces. Results for experiments must include software/parameters, seed or seed series, digest if available, pass/fail, interpretation and limitations.
