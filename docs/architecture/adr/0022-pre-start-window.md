# ADR 0022 — Pre-start window
Status: accepted-for-prototype
Date: 2026-12-23

## Context and evidence
Owner, 2026-12-22 (game UI task): "before the start — a window to choose who takes part and the race type"; participants "from a file; for now create a default test file" (G2, ADR-0019); race type = 1, 2 or 4 horses. The game window (G4, ADR-0021) chose the race without asking until this stage.

## Decision
- **The window** (viewer/apps/race_viewer/lib/game/prestart_panel.dart) opens when the game starts and after each race. Everything comes from the roster the host sends in `session.hello` (names and choices only, ADR-0020):
  - left: the race type (its name; the tooltip says how many horses), the track (lanes, default laps), laps (−/+, back to the default), the seed (a die gives another), what keeps the race from starting, and Start;
  - right: the crews, one card each — driver, the race type's number of horses, chariot — each a list of the current one and the free ones, so nobody and no chariot can be picked twice; «Правлю я» marks the crew the player drives (one at most; none: the player only watches); a crew can be removed, and one with free driver, horses and chariot added up to the race type's limit (8 without one).
- **The model** `RaceChoice` (lib/game/race_choice.dart, pure Dart): the initial choice (bigas if there are any, the first track, up to six crews in roster order, the player first — the same race the G4 window started without asking, now `quickSetup` = `RaceChoice.initial(...).toSetup()`); a new race type gives every crew its number of horses (keeping those it has, adding free ones) and drops crews past its limit and the laps set by hand; `problems()` in Russian; `toSetup()` gives the race-setup document with explicit crew IDs (`crew.` and the driver ID without `driver.`) and `raceId` `race.<type>.<track>` (prefixes dropped).
- **Flow**: Start sends `start` with the setup and shows the race. A start the host refuses brings the window back with the reason and the choice kept. After a race, «Новый заезд» opens the window with the last choice. In the middle of a race, «Выбор заезда» asks first (starting another race ends this one) and «Вернуться к заезду» goes back. Keys of the race window do nothing while choosing.
- `race_viewer --game --quick …` keeps the old behaviour (the race chosen without asking); the recorded transcripts of the game tests use the same initial choice (seed 1).

## Alternatives
Free choice of anybody anywhere with errors shown: the lists of free entries make the common mistakes impossible, and `problems()` still covers what lists cannot (a race type with too few horses left). Writing the choice to a setup file: nothing needs it yet; the setup can be saved later beside the roster. Showing attributes of characters: the hello roster carries none outside debug scope (ADR-0020); what the player may see of their own stable is a question for the formula stage.

## Contract/version impact
None: the window writes the race-setup document of ADR-0019 through race-session/1.

## Verification
viewer/apps/race_viewer/test/prestart_test.dart: the initial choice equals the quick setup; race types set the horses of every crew without repeats; crews added and removed, the player toggled, the limit; problems for a driver, horses and a chariot used twice and for no crews; laps from type/track and in the setup; the window: choosing quadrigas on the small oval with 4 laps, five crews and the second crew driven by the player sends exactly that setup; a refused start comes back with the reason; the default choice starts the recorded race; «Выбор заезда» asks, keys do nothing while choosing, «Вернуться к заезду» goes back and the race goes on; golden `game_light_prestart.png`. Played under Xvfb with the real host: quadrigas on the small oval from the window.
