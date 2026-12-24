# ADR 0028 — The crew card in the race window
Status: accepted-for-prototype
Date: 2026-12-24

## Context and evidence
Owner, 2026-12-24 (game UI task, item 6): "on pressing a particular chariot in the left panel a new panel opens with the known characteristics of the chariot, the driver and the horses". Asked back, the owner agreed to a card over the map with «Закрыть», hidden values staying hidden. The owner's game UI spec (2026-12-22) keeps rivals' hidden psychology hidden; the race view in `player` scope carries forces, fear, will to win and the parts' condition only for the player's crews (ADR-0021).

## Decision
- **Knowledge** — a named decision object with its stub rule, `CrewKnowledge` (viewer/apps/race_viewer/lib/game/crew_card.dart), as the owner's rule for decisions asks (2026-12-21):
  - Every crew: names, the race state (place, lap, section, lane, speed, state, marks), and the chariot's parts with what they do (equipment is public, ADR-0024).
  - The player's own crews: forces of the driver and each horse, fear and will to win, each part's condition (`CrewKnowledge.knowsCondition`). The race view carries them only for the player's crews in the game's `player` scope; in `--scope debug` it carries them for every crew, and the card still shows them only for the player's.
  - Also for the player's own crews: the characters' values in this race (worldview, mental and physical characteristics, skills, traits: the roster's, or the pre-start window's changes, ADR-0025) and the non-zero relationships inside the crew (ADR-0026).
  - Rivals show «Силы, состояние снаряжения и характер соперников скрыты.» instead; the line names only what the two rules leave out.
  - The pre-start window shows every character's values; the owner keeps it so (2026-12-24: «скрывать на стартовом экране не надо»). In the race the card keeps rivals' characters hidden, as the race window always has; `CrewKnowledge` is the one place to change that.
- **The window**: a press on a crew in the participants list opens its card in the top left of the map, at most 400 px wide and as tall as the map, scrolling inside. The pressed row is highlighted. Pressing the same crew again, «Закрыть» or Esc (also while a button holds the focus) closes the card; another crew replaces it. The card follows the race: its values are those of the snapshot on screen. A new race closes it. The legend stays under it; the map can still be panned beside it. On the smallest window (960x600) the map is small and the card covers most of it until closed. A part the roster does not know shows as «Неизвестная деталь» with its ID; a ready chariot (no parts in the setup) shows its name and, for the player's crew, its parts' condition. The participant rows read as buttons, the open one as selected, to screen readers.
- **Data**: the window keeps, from the setup it sent, each crew's three part type IDs and (for a race chosen in the pre-start window) that choice, so the card shows this race's values; a quick race shows the roster's.

## Alternatives
A side panel in place of «Ваша колесница»: the owner chose a card over the map. Showing rivals' characters because the pre-start window already shows them: the owner's spec keeps rivals' psychology hidden in the race, and the pre-start question is still open.

## Contract/version impact
None outside the viewer.

## Verification
viewer/apps/race_viewer/test/game_test.dart: a rival's card shows the race, the parts and the names, and says that the rest is hidden (no worldview, no forces); a rival's card hides forces and condition even when the race view carries them (debug); the player's card shows the characters' values and forces for the driver and each horse and the crew's non-zero relationships; a ready chariot shows its condition; the card closes by «Закрыть», by pressing the crew again and by Esc while a control holds the focus; it fits the smallest window (960x600; golden game_light_crew_card.png). Played under Xvfb with the real host.

## Review — 2026-12-24
A no-context review found no high issues. Medium, fixed: forces and part condition reached a rival's card in `--scope debug`, and the hidden note hung on the characters' rule alone (now `CrewKnowledge.knowsCondition` gates them and the note names what is left out); Esc did nothing while a button held the focus. Low, fixed: the Esc test forced the focus; no tests for the crew's relationships, the debug case or a ready chariot; a negative width on a very narrow map; rows without button semantics; an unknown part shown as a bare ID; a ready chariot lost its condition; a stale comment on what the hello carries. Left as is: on the smallest window the card covers most of the map (said above); a card left open while choosing the next race stays until that race starts.
