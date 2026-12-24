# race-session/1 — game window ↔ simulation

Status: working draft (stage G3, [ADR-0020](../architecture/adr/0020-game-session-channel.md)).

The game window starts one host process for the whole game and talks to it over the process's standard streams:

```
race-cli serve <roster> [--relations F] [--rules R] [--policy utility|greedy] [--catalog C] [--injuries I]
               [--step N] [--scope player|public|debug]
```

- **stdin**: commands from the window, one JSON object per line (UTF-8, `\n`; blank lines are skipped; JSON5 is read too, as for files, but windows should send plain JSON).
- **stdout**: one JSON object per line. Lines whose `kind` starts with `session.` are session messages; every other line is a frame of the current race's [race-presentation/1](PRESENTATION.md) stream (`begin`, `snapshot`, `effect`, `end`), unchanged. Each race has its own presentation stream: it opens with `begin` right after `session.started` and closes with `end`.
- **stderr**: diagnostics only (usage errors too).

With `--relations` (H4, ADR-0026) the relations file's relationships replace the roster's own before anything else. The roster is validated when the host starts (exit 1 and the problems on stderr when it is not valid; exit 2 and the usage on stderr on a usage error). The policy defaults to `utility` (`scripted` is not offered: serve takes no script); the rules default to the built-in baseline. Exit codes after the start: 0 after `quit` or the end of stdin; 1 when stdout failed (the window went away) or when the race stream stopped on a frame the presenter refused (a host bug: stderr says why and the host stops reading commands).

## Commands

| `cmd` | Fields | Effect | Final reply |
|---|---|---|---|
| `start` | `setup`: a race-setup document ([CONTENT.md](CONTENT.md), ADR-0019) for the host's roster | Builds the race input from the roster and the setup and starts the race. A race in progress ends first: its stream ends with `end` reason `aborted`. Writes `session.started`, the race's `begin`, a snapshot of the start | `session.paused` (reason `step`) or `session.rejected` |
| `step` | `ticks`: 1 or more | Runs up to `ticks` ticks, one at a time, with effects and a snapshot after each. Stops early when a player crew's decision is due (writes the effects that led there, then one `session.decision` per waiting crew) or when the race ends (its last snapshot, `end`, and `session.outcome` for a completed race) | `session.paused` or `session.rejected` |
| `action` | `crewId`, `value`: an action ID | Answers the crew's pending decision with a driver action; once every waiting crew has answered, the next `step` resumes the tick | `session.accepted` or `session.rejected` |
| `signal` | `crewId`, `value`: `push`, `hold`, `careful`, `none`, `withdraw` | The owner's signal; it lasts until another replaces it (ADR-0016) and applies from the next tick | `session.accepted` or `session.rejected` |
| `quit` | — | Ends an open race (`end` reason `aborted`); the host exits with code 0 | `session.accepted` |

Unknown fields and unknown commands are refused. The end of stdin acts as `quit` without the reply.

**Every command gets exactly one final reply**, and replies come in the order of the commands, so the window may send a command before the previous reply arrives. A refused command changes nothing.

## Messages

| `kind` | Fields | When |
|---|---|---|
| `session.hello` | `protocol`: `race-session`, `schemaVersion`: 1, `stepTicks` (the window's default step, `--step`, 10), `rosterView`: `public` or `full`, `roster` (see below) | First line, once |
| `session.started` | `raceId`, `tickDurationUs`, `playerCrews` (crew IDs with `controlMode` `player_driver`) | A race started |
| `session.decision` | `tick`, `crewId`, `options`: `actionId`, `available`, `failed` (the requirement that does not hold, when not available), `utility` (the policy's rating, a hint) | A player crew waits for its action |
| `session.paused` | `tick`, `reason`: `step` (the step's ticks ran, or the race just started), `decision`, `completed`, `faulted` | Final reply to `start` and `step`: the host waits for the next command |
| `session.accepted` | `cmd` | Final reply to `action`, `signal`, `quit` |
| `session.rejected` | `cmd` (the command named by the line, or `unknown` when it names none), `reason`, optional `issues` (human-readable lines) | A command was refused |
| `session.outcome` | `outcome`: the race-outcome document ([RACE_API.md](RACE_API.md)); outside `--scope debug` its `actors` (final Stamina) and `equipment` keep only the player's crews, like the frames | A race completed, after its `end` frame (a faulted race has none: `end` reason `faulted`, then `session.paused` reason `faulted`) |

Rejection reasons: `invalid_command` (the line is not JSON or not a command; `issues` say why), `invalid_setup` (the roster cannot build the setup; `issues` carry the roster's codes), `invalid_race` (the race refused the built input), `ports_unavailable`, `no_race` (no race is open: none started, or it ended), `decision_pending` (a `step` while a decision waits), and the race core's own command rejections (`unknown_crew`, `crew_not_racing`, `not_waiting`, `no_decision_pending`, `already_answered`, `unknown_action`, `horse_action`, `action_unavailable`, `unknown_signal`; RACE_API.md).

## Rules

- A step is a whole number of ticks; the window animates between snapshots, as the viewer does for any stream.
- Showing never changes the race: a race run through the host ends with the same digest as the same input and commands run directly (tests/game_host_test.cpp).
- `--scope player` (default, G4, ADR-0021) puts hidden values (stamina, condition, fear…) only on the player's crews, so the window can show the player's own chariot while the rivals' psychology stays hidden (owner 2026-12-22); `--scope public` keeps all hidden values out; `--scope debug` adds them for every crew, for development.
- The roster in `session.hello` is the roster the host read, written back by the host (comments dropped, defaults filled). With `--scope player` or `public` it is a view for choosing a race (`rosterView` `public`): `rosterId`; `drivers` and `horses` whole — name, Stamina, attributes, worldview, skills, traits (H3, ADR-0025: the pre-start window shows and edits them; in the race the `player` scope still hides other crews' values); the `skills` and `traits` lists when the roster has them; `relationships` (H4, ADR-0026); `chariots` (may be empty); `componentTypes` with their names and parameters (H2, ADR-0024: equipment is public); `tracks` with their sections; `raceTypes`. With `--scope debug` it is the whole roster document (`rosterView` `full`).
- The Dart side is `package:race_presentation_protocol/race_session.dart` (`GameSession`, commands, messages).

## Example

```
> (host starts)
< {"kind":"session.hello","protocol":"race-session","schemaVersion":1,"stepTicks":10,"roster":{...}}
> {"cmd":"start","setup":{"kind":"race-setup","schemaVersion":1,"raceId":"race.default.biga",...}}
< {"kind":"session.started","raceId":"race.default.biga","tickDurationUs":100000,"playerCrews":["crew.cassius"]}
< {"kind":"begin","protocol":"race-presentation",...}
< {"kind":"snapshot","tick":0,...}
< {"kind":"session.paused","tick":0,"reason":"step"}
> {"cmd":"step","ticks":10}
< {"kind":"effect","effectId":"started",...}
< {"kind":"snapshot","tick":0,...}
< {"kind":"session.decision","tick":0,"crewId":"crew.cassius","options":[{"actionId":"accelerate","available":true,"utility":4.16},...]}
< {"kind":"session.paused","tick":0,"reason":"decision"}
> {"cmd":"action","crewId":"crew.cassius","value":"accelerate"}
< {"kind":"session.accepted","cmd":"action"}
> {"cmd":"step","ticks":10}
< {"kind":"snapshot","tick":1,...}
...
< {"kind":"session.paused","tick":10,"reason":"step"}
> {"cmd":"quit"}
< {"kind":"end","reason":"aborted"}
< {"kind":"session.accepted","cmd":"quit"}
```
