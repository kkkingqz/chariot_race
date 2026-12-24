# ADR 0024 — Chariots assembled from parts in the pre-start window
Status: accepted-for-prototype
Date: 2026-12-24

## Context and evidence
Owner, 2026-12-24 (game UI task, item 2): "on the start screen we build chariots from parts (3 variants of the 3 parts from the documentation)". Asked back, the owner agreed: three variants of each part, the parts chosen for each crew on the screen, the ready chariots of the roster file dropped.
GDD §22 names the three components — frame (Каркас), running gear (Ходовая), harness (Сбруя) — each with its own race-relevant characteristics, and says a component type, once bought, is available to the school's crews: "one unlocked type may be used by several crews". It gives no variants or numbers. The race input has carried the three component types per crew since schema 3 (ADR-0012); G2 (ADR-0019) reached them only through ready roster chariots.

## Decision
- **Roster** (schema 1, additive): a component type may carry a display `name` (roster only, kept in `Roster::componentNames`; the race input's types have no name). `chariots` is optional; a roster without ready chariots must have a component type of each kind. A name for an unknown type is refused.
- **Default roster** (fixtures/roster/default_roster.json5): no ready chariots; nine named parts with stub parameters (tuning is the formula stage, owner 2026-12-21):
  - frames «Лёгкий каркас» (durability 0.8, handling 1.05, 130 kg), «Обычный каркас» (1.0, 1.0, 160 kg), «Тяжёлый каркас» (1.4, 0.95, 190 kg);
  - running gear «Обычная ходовая» (durability 1.0, handling 1.0, rolling drag 0.02), «Гоночная ходовая» (0.8, 1.1, 0.01), «Прочная ходовая» (1.3, 0.95, 0.025);
  - harness «Свободная сбруя» (control 0.9, durability 1.1, transfer 0.95), «Обычная сбруя» (1.0, 1.0, 1.0), «Тугая сбруя» (1.15, 0.9, 1.05).
  The light and heavy frames, standard and racing gear and standard and tight harness keep the values they had; the other three are new.
- **Race setup** (schema 1, additive): a crew gives either `chariotId` (a ready roster chariot, once per race, as before) or `frameTypeId`, `runningGearTypeId` and `harnessTypeId` — all three, each a roster type of that kind; never both. Parts may serve several crews (GDD §22). `buildRaceInput` puts the parts into the crew as a ready chariot's were; issues: `invalid_setup` (a part missing, or both ways given), `unknown_component_type`, `wrong_component_kind`. The default setup, the session fixture and the H1 regression setups now give the parts the ready chariots had, so their races are unchanged.
- **Session** (race-session/1, additive): the public roster view in `session.hello` also carries `componentTypes` with names and parameters — equipment is known to everyone (what the player may not see is characters' hidden values, ADR-0020). The Dart `RosterSummary` reads them as `components` (`RosterComponent`: type ID, kind, name, parameters), `componentsOf(kind)`, and `nameOf` knows part names; `chariots` may be missing.
- **The window**: each crew card shows Каркас, Ходовая and Сбруя in place of the chariot; each list holds every part of the kind with what it does (mass, handling, control, transfer, rolling drag, durability — stub values); the field shows the part's short name («Гоночная» under «Ходовая»). Crews start with different chariots: crew i takes part (i + k·(1 + i div n)) mod n of kind k, so the first nine crews of three parts each differ. Adding a crew no longer needs a free chariot. The race window names a crew's chariot by its parts («Лёгкий каркас, гоночная ходовая, тугая сбруя»).

## Alternatives
Keeping ready chariots beside the parts in the default roster: the owner asked to drop them; the core still reads them so other roster files keep working. Making each part usable once per race: GDD §22 makes a type a school's equipment, not a thing. Giving parts names in the race input: names are presentation; the race only needs the parameters.

## Contract/version impact
Roster: optional `componentTypes[].name`, optional `chariots`. Race setup: crew `frameTypeId`/`runningGearTypeId`/`harnessTypeId` beside `chariotId` (one way only). Session hello public view: `componentTypes`. Race input unchanged.

## Verification
tests/roster_test.cpp (the default roster has nine named parts and no ready chariots; unknown, wrong-kind and missing parts and both ways refused; two crews may race the same parts; a roster with ready chariots still builds, a chariot twice and an unknown chariot refused; a roster without chariots needs every kind; a name for an unknown part refused; JSON with a wrong `typeId` or part type refused); tests/game_host_test.cpp (the public roster carries the nine parts with names and parameters, no ready chariots); CTest `cli-serve`, `cli-build`, H1 regression races unchanged; viewer/apps/race_viewer/test/prestart_test.dart (crews start with different chariots, a part set goes into the setup without `chariotId`, the chariot's name from its parts, crews added up to eight need no chariots; problems for a missing part, shared parts allowed); the recorded game transcripts again. Played under Xvfb with the real host.
