# ADR 0003 — Local logical clock and decision boundaries
Status: proposed (numerics and exact rules open). Date: 2026-12-20.

Propose fixed logical dt around 0.1–0.2 seconds as initial hypothesis. Section entry and selected incidents trigger higher-level intentions. Advance each crew from a common snapshot, resolve contacts and apply in shared phases; pause at unresolved player input without advancing logical time. Do not equate frame or world tick to local tick. Alternatives: section-only outcomes, wall-clock physics, event-driven variable timestep. First test stability and sensitivity to dt, swept collisions, same commands across host modes. Need define exact crossing/finish/tie rules and supported numeric/RNG profile before P1/P2 acceptance.
