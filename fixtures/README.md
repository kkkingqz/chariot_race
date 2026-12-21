# Fixtures
Synthetic inputs, not balanced racing content.

- `demo_input.hpp` + `minimal_race_input.json` — P0 schema 1 profile (two crews, 1/2/4-horse variants in C++). The JSON file now loads through the adapter and equals the typed fixture.
- `lanes_input.hpp` + `lanes/oval_v2.json` — schema 2 demo oval: 4 lanes, two turns of radius 30 m (lane spacing 1.5 m), 2 laps, 6 crews in two start rows.
- `lanes/oval_v3.json` — schema 3 twin of the demo oval (`actorsDemoInput`): attributes that differ by crew, a driving skill, a trait, light and heavy frames, standard running gear and harness.
- `lanes/oval_script.json` — scripted pace for the demo oval (P1 reference policy).
- `rules/baseline.json` — the baseline ruleset; equals the defaults in rules.hpp (test hypotheses, not history).

New fixtures should state the intended scenario and assumptions.
