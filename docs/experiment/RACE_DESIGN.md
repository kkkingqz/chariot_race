# Race design — domain rules and open math

Derived from GDD sections 19–25. No new gameplay systems justified here. Reference: [detailed proposal](../reference/Chariot_Race_Simulation_Module_Proposal_v0.1.md).

## Domain
Race is a local contest of crews. One driver, ordered 1/2/4 horse participants, three equipment components. Each actor has own Stamina and potential intentions. Starting characteristics and existing effects come from world; no permanent MaxSpeed field. Additional race-local states in full model: Pain, Fear, WillToWin, Excitement/Arousal (0–100 in GDD working scales). Stamina is same underlying resource as outside race. Individual horses matter, not simple average; weakest link, relationships and synchronization affect pulling/control. Multiple-lane progress along track, speed, current and target lateral line; lap/section derived.

## Track
Reusable section types straight, turn, rough, dangerous obstacle, narrow. One static fixture first; 10 authored tracks later. Each section needs center/reference length, lateral bounds, curvature, surface/obstacle parameters. Propose local signed lateral offset and reference progress; actual path length depends on curvature/offset. Inner path of bend shorter, but can be dense/risky. No teleport on line change. A crew has width and swept region. Exact geometry and collision parameters still TBD. Lane definitions in P0 are conservative nominal indices, not promised final representation.

## Decisions
Decision point is usually section entry, possible rare signals or critical events; crews need not enter simultaneously. Action examples: increase/hold/restrain pace, focus control, pass/block/avoid/safe path. GDD supports aggressive racing choices, implemented as ordinary action attempts and contact risk; no separate cheating system. Player controlling own driver chooses allowed actions; horses always autonomous. Owner's signal to NPC driver is a decision factor, not guarantee. RacePlan supplies pre-start preferences.

Utility outline from GDD:
- Hard Requirements determine availability, not a huge negative utility.
- Primary weight -3…+3 uses M(w)=sign(w)*(2^abs(w)-1) (working curve).
- Secondary weight -3…+3 linear.
- source normalization (attr 1…6 → 0…1; relationship -3…+3 → -1…+1; RaceState 0…100 → 0…1; worldview defined as category/working -1/0/+1).
- U = Base + sum Primary + sum Secondary + Traits + Context.
- Exact actions, activations, stochastic selection, policy numeric profile require specification. Explain chosen vs alternatives with contributors and hard requirements.
- Intent doesn't decide success. CrewDynamics resolves actual agreement and achievable effort; Movement/Contact/Injury calculate actual effects.

## Physical model proposal
2D kinematic, not rigid-body wheels/hoof-level simulation. Model acceleration/braking, load, turning and lateral limits, traction/coordination and condition. No fixed formula accepted yet. Calculate tentative motions from common state then resolve interactions; current position must not be changed before neighbors compute intentions. Actual load determines Stamina cost. Contact or overload may cause component damage/injury; local consequence must affect remaining race. Risk should come from situations, actual conditions and causal events, not flat death roll.

## Race finish
Crossing distance includes lap count and reference geometry. Record time within tick to distinguish simultaneous crossings per chosen rule. Status finished/DNF (and fault/aborted separately); DNF never given invented finish time. Need explicit tie/deadline/collision-at-finish semantics; P0 maxTicks is computational guard, not sporting time limit. External Rating/prize uses approved classification.

## Workbench UX goals (future)
Track schematic with crew markers and lateral positions; play/pause/step; clock/section; own actor Stamina, intentions, alerts; chronology and decision trace; edit/reload scenario and seed; run batch and compare distributions. Do not recompute physical simulation in UI, hide competitors' private psychology in normal presentation scope. Diagnostic authority separate from product UI. No engine-specific workbench design is mandated.
