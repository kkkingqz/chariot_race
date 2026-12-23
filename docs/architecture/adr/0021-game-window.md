# ADR 0021 — Game window and player scope
Status: accepted-for-prototype
Date: 2026-12-23

## Context and evidence
Owner, 2026-12-22 (game UI task): "the game window is split into 4 parts. Top, left to right: a panel listing the participants with information about them, the main map (what there is now; only it zooms), a panel of the chariot the player drives. Below, across the whole width, a panel with the log and the control buttons"; the race is turn-based, a step advances a set number of ticks; it stops when the player's driver needs a decision; "the picture moves smoothly"; the player's action choice is "at the bottom"; rivals' hidden psychology stays hidden. G3 (ADR-0020) gave the two-way channel; the pre-start window is G5.
The panel of the player's own chariot needs values that race-presentation/1 shows only in `debug` scope (stamina, condition of the equipment, fear), and `debug` would also show them for the rivals.

## Decision
- **Presentation scope `player`**: hidden values (`debug` in a snapshot) only for crews whose `controlMode` in `begin` is `player_driver`; the C++ writer checks (`hiddenValuesShown`), the Dart reader refuses a rival's hidden value. `race-cli serve` uses `player` by default (`--scope player|public|debug`); `race-cli present` accepts it too. The roster in `session.hello` stays the public view in `player` scope.
- **Game window** (`race_viewer --game <host> <args…>`, viewer/apps/race_viewer/lib/game/): starts the host (`race-cli serve <roster> …`), wraps its streams in `GameSession` and shows four parts:
  - top left, participants in running order (final places once the race gives them; until then finished crews in finish order, racing crews by distance, then the crews out of the race — the core gives places only at the end), with position, name (the driver's from the roster), lap, kind of section, gap to the leader in metres, speed in km/h, state and badge icons; the player's crew is marked; no hidden values;
  - middle, the map: the existing painter, camera, wheel zoom and drag; only it zooms; a button fits the track;
  - top right, the player's chariot: names (driver, chariot, horses), place, lap, section, lane, speed, state, the action in progress, the owner's signal, badges, and bars for the stamina of the driver and each horse, the condition of frame, running gear and harness, the driver's fear and will to win (player scope);
  - bottom, across the width: the log (effects up to the tick on screen, in words: start, overtakes, contacts, attacks, refusals, injuries, failures, wrecks, finishes, the result; the player's answers, decisions due, refusals of the host) and the controls: the step of N ticks (default from `session.hello`, menu 1…100), "До решения" (steps of 50 until a decision or the end), playback speed, the owner's signals (withdrawing asks first), the decision with every option (closed ones shown disabled with the requirement that is missing, the best-rated one marked "совет"), and "Новый заезд" after the end.
- **Smooth steps**: the window plays the race with the viewer's `PlayerController`, live lag 0: a step's snapshots arrive at once, playback runs through them in race time (× the chosen speed) and stops at the newest.
- **Keys**: Enter — a step, or the recommended action when a decision waits; 1–9 — the open option with that number; Space — a step; F — fit the track.
- **Until G5**: the race is chosen from the roster without asking (`quickSetup`): the race type with two horses (else the first), the first track, up to six crews (drivers, horses and chariots in roster order), the player drives the first, a seed from the clock. The AppImage starts the game with `--game`.

## Alternatives
Sending the player's own values in a session message beside the snapshots: two sources for one picture, and a value per tick outside the presentation stream. Showing places only from the core: the list would read "–" for the whole race. A separate Flutter app for the game: the viewer already holds the painter, camera, player and content.

## Contract/version impact
race-presentation/1 gains the scope value `player` (a new enum value of an optional field; old streams read as before; readers that do not know it refuse such a stream). race-session/1 default scope becomes `player`. No change to RaceInput or the race core.

## Verification
tests/projection_test.cpp (player scope: own crew has hidden values, rivals none, a rival's hidden value refused, writer accepts); tests/game_host_test.cpp (serve's default scope is player); Dart `player_scope_test.dart`; app tests `game_test.dart` (a recorded transcript of the real host: the four parts, a step that stops at the decision, the step button waiting, the recommended answer, more steps, smooth playback between ticks, withdraw asks first, golden `game_light_decision.png`) and `game_logic_test.dart` (quick setup, running order and positions, log texts); played whole races against the real host in the built window under Xvfb.
