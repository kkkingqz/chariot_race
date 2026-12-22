# Границы и ответственность текущего модуля

RaceSimulation — один независимый bounded domain из целевого framework. Вход создаётся внешним composition root, заезд исполняется в памяти, итог возвращается хосту. Авторитетный RaceSession реализован с P1 (include/chariot/race/session.hpp): движение по дорожкам, финиш, события, итог. TrackModel, кинематика и случайные потоки — отдельные чистые части ядра.

```mermaid
flowchart TD
  World[World owners / fixture] --> Builder[Input adapter]
  Builder --> Input[RaceInput immutable]
  Input --> Session[RaceSession]
  Host[CLI / Workbench / future UE] --> |RaceCommand| Session
  Session --> |RaceView, facts| Host
  Session --> |RaceOutcome| Integration[World integration coordinator]
  Integration --> Owners[Character / Injury / Rating / Economy / History]
```

## Операции
- Start validated RaceInput; input snapshot immutable.
- Advance up to N logical ticks; pause at unresolved interactive decision points (same logical time).
- Submit validated commands; no late/duplicate effect.
- Query read-only views and events.
- Outcome only completed officially; fault/abort not sporting DNF.
- Checkpoint/replay later; same engine.

## Ownership
| State | Owner | Visibility / lifetime |
|---|---|---|
| Character, relations, skills, traits, permanent Stamina, school, rating | External | Start projection, not mutable by core |
| Track/equipment definitions, ruleset | Input | Immutable for session |
| Positions, speed, lateral, active intent, race time | RaceSession | Local authoritative |
| Stamina and race-local mental state per actor, component Condition | RaceSession | Updated during race |
| Injury/death resolved locally; policy computes result | RaceSession | Immediate local effect, applied to world after commit |
| Race events & result | RaceSession | Exported facts, not commands |
| Permanent aftermath and world history | External owners | Through integration |
| Camera, UI selection, frame interpolation | Host | Never control race authority |
| Presentation snapshots and effects | Derived from RaceView/events by race_presentation (ADR-0005) | Output only; presenter cannot write back |

## Internal composition
| Part | Reads | Writes/returns |
|---|---|---|
| TrackModel | TrackDefinition, progress/lateral | Track observations/path conversion |
| SituationBuilder | Snapshot, actor identity & visibility | Immutable situation for actor |
| ActionRules | Situation, rules | Available actions, reasons if prohibited |
| DecisionPolicy | Allowed actions, situation, RNG capability | Intent and decision trace |
| RaceChecks (IRaceChecks, ADR-0010) | Named check context: frame (seed, tick, incident), crews involved | Answer to one on-track decision or chance; stub until P2D |
| CrewDynamics | Intent of driver/horses, condition, skills, relations | Effort, coordination, actuation |
| Movement | Snapshot + actuation + geometry | Proposed motion, no committed positions |
| ContactResolver | All swept candidates | Consistent contact facts/adjusted motion |
| LoadAndCondition | Actual motion, contact, load | Local Stamina/Condition changes |
| InjuryResolution | Incident severity, actor context, RNG capability | Typed injury/death/incapacity outcomes |
| RaceRules | Committed state/finish times | Classification or continuation |
| RaceDiagnostics | Facts and snapshots | Telemetry/trace only |
| RaceSession | All local data and staged results | Canonical commit, phase coordination |

These logical responsibilities need not be separate CMake libraries. Keep each testable pure calculation independent where practical. RaceSession is orchestrator; avoid hidden mutual calls and mutable global registry.

Reference policies live outside core behind explicit ports in later phases. Generic DecisionSystem must not depend on RaceSession. A reference policy can interpret GDD utility factors, but action availability, crew composition, movement and collision are race domain. Future InjurySystem can be connected via a typed policy; never re-roll an injury on world commit.

## Important excluded scope
Qualification, calendar, prize/economy, teaching/XP, treatment, SchoolMemory, post-race relationship semantics, public stories, full NPC psychology engine, database, Unreal. Their world design is included in docs/world, not as code dependencies.
