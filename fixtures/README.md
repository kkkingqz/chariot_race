# Fixtures
Synthetic inputs, not balanced racing content.

- `demo_input.hpp` + `minimal_race_input.json` — P0 schema 1 profile (two crews, 1/2/4-horse variants in C++). The JSON file now loads through the adapter and equals the typed fixture.
- `lanes_input.hpp` + `lanes/oval_v2.json` — schema 2 demo oval: 4 lanes, two turns of radius 30 m (lane spacing 1.5 m), 2 laps, 6 crews in two start rows.
- `lanes/oval_v3.json` — schema 3 twin of the demo oval (`actorsDemoInput`): attributes that differ by crew, a driving skill, a trait, light and heavy frames, standard running gear and harness.
- `lanes/oval_v4.json` — schema 4 twin (`decisionsDemoInput`): varied temperament, will and pride, a race plan per crew and relationships between neighbouring drivers.
- `lanes/oval_v5.json` — schema 5 twin (`surfacesDemoInput`, ADR-0018): the schema 4 race on an oval whose back straight is rough ground (roughness 0.6) and a log across lanes 0 and 1.
- `lanes/oval_v4_player.json` + `lanes/oval_v4_player_journal.jsonl` — crew.1 driven by the player, crew.4 owner-observed; the journal was recorded with `race-cli play` (accelerate twice, then hold_pace, and a push signal for crew.4) and replays with `run --policy utility --commands`; `lanes/oval_v4_player_answers.jsonl` holds the same answers in the order they were sent to `play` (used by the cli-play-then-replay test).
- `catalog/starter.json` — the built-in starter action catalogue as a file (placeholder weights).
- `catalog/injuries.json` — the built-in starter injury catalogue as a file (placeholder numbers).
- `lanes/oval_script.json` — scripted pace for the demo oval (P1 reference policy).
- `rules/baseline.json` — the baseline ruleset; equals the defaults in rules.hpp (test hypotheses, not history).
- `presentation/oval_race.jsonl` — the real race of `lanes/oval_v5.json` (since G1; `oval_v4.json` before) (utility, baseline), записанный `race-cli present … --scope debug --every 5`; golden-файл CTest `cli-present-race-golden` (Linux) и встроенное демо просмотрщика. Обновлять той же командой после намеренного изменения заезда или проекции.
- `roster/default_roster.json5` — default test roster (G2, ADR-0019): 8 drivers and 24 horses with names, 8 chariots, the big oval with rough ground and a log, a small oval with a narrowing, three race types (1, 2, 4 horses). Random attributes, not balance.
- `roster/default_relations.json5` — the default roster's relationships (H4, ADR-0026; `kind: race-relations`): six driver pairs and three with horses, directed, −3..+3; a pair not listed is 0 0 0. Every default game run passes it with `--relations`.
- `roster/bad_relations.json` — a relations file naming a character the roster lacks (CTest `cli-roster-bad-relations` expects it refused).
- `roster/default_setup.json5` — default test race setup: bigas on the big oval, six crews, the first driven by the player; `race-cli build` turns the two files into a race input.
- `session/default_commands.jsonl` — race-session/1 commands (G3, ADR-0020) for `race-cli serve` with the default roster: start the default setup, a step of 10 ticks (it stops at the player's first decision), accelerate, a push signal, another step, quit (CTest `cli-serve`, smoke).
- `presentation/scripted_demo.hpp` + `presentation/scripted_demo.jsonl` — a hand-scripted race-presentation/1 stream (speeds and lateral moves written by hand; no rules, decisions or physics) and its golden output, refreshed with `race-cli present-demo --out fixtures/presentation/scripted_demo.jsonl` after an intended change.

New fixtures should state the intended scenario and assumptions.
