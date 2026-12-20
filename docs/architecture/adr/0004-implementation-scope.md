# ADR 0004 — Deliver contracts first, not the entire framework
Status: accepted-for-prototype; scope proposal. Date: 2026-12-20.

This initial bundle supplies P0 type/checking scaffolding and full reference context. P1 onwards implements physical mechanics. JSON5 parsing, Lua, generic DSL/triggers, Workbench, external commit and cross-platform deterministic profile are separate tasks. Do not add fake implementations that pretend to simulate a race. Keep simple native reference policies until port semantics are proven; extract reusable DecisionSystem with a second consumer. This choice avoids prematurely freezing unconfirmed math and generic services. Verify P0 scope and track actual progress in STATUS.
