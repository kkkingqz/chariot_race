# ADR 0002 — Input snapshot and committed outcome
Status: accepted-for-prototype. Date: 2026-12-20.

RaceSession owns local transient state (including Stamina during active race), world owns long-lived characters, relations and money. Snapshot once, no live DB lookups; typed outcomes/facts, later external validated/idempotent application. During race reservation/revision protects against conflicting world changes. No permanent writes on live presentation events. Alternatives: let race mutate world directly or run a whole cloned world; both obscure ownership/coupling. Consequences: input must be sufficient; adapter and commit semantics required. Verify via fake-world integration in P6.
