# Proposed race skills (for the formula stage)
Status: proposal, 2026-12-22. Owner: "about 15 for the driver and for the horses, some the same; propose a list, we discuss it at the formula stage." Only `driving` is read today (ADR-0012). Levels 1..6, 3 = average, a missing skill counts as 3. IDs are content data; nothing below is wired yet.

## Shared (driver and horse, same ID)
| ID | Meaning | Would be read by |
|---|---|---|
| start | reaction to the start signal | acceleration in the first seconds |
| pacing | spreading effort over the distance | StaminaUse, accelerate/restrain utilities |
| cornering | holding speed and line in a turn | CornerSpeed, LaneChangeAttempt on a turn |
| lane_change | changing lanes cleanly | LaneChangeAttempt, ForcedSideEntry |
| sprint | the final push | top speed on the last lap |
| hazard | seeing and avoiding debris and narrowings | ObstacleNotice, NarrowingApproach, dodges |
| composure | driver: cool head in a pack; horse: calm among panicking horses | race-state updates (fear), panic utility |

## Driver only
| ID | Meaning | Would be read by |
|---|---|---|
| driving | general driving (read today) | handling, coordination |
| reins | holding the reins economically | driver StaminaUse, ControlRecovery |
| team_handling | driving two and four horses together | coordination, CrewDynamics |
| overtaking | judging and making a pass | overtake utility, MergeContest |
| blocking | holding a rival behind | block utility |
| whip | whip use on own horses and on rivals | strike, Aggression, horse response |
| aggression | cutting in and pressing | cut_in/press utilities, Aggression check |
| falling | falling well in a crash | InjuryRisk for wrecks |

## Horse only
| ID | Meaning | Would be read by |
|---|---|---|
| obedience | doing what the driver asks | obey/refuse_risky utilities |
| teamwork | running in step with the other horses | coordination |
| bravery | staying steady in contacts and crowds | fear updates, panic utility |
| rough_ground | running on rough sections | speed on rough sections |
| economy | running economically | horse StaminaUse |
| acceleration | quick speed gain | HorseCapability acceleration |
| whip_response | reacting to the whip | effect of the driver's whip, StrikeImpact |
| bracing | taking a push without losing balance | ControlLoss, InjuryRisk for contacts |
