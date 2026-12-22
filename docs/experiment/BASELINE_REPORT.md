# Starter verification report — 2026-12-20

Scope: P0 input contracts and repository scaffolding only.

- Compiler: GCC 14.2.0 (Linux), C++20, -Wall -Wextra -Wpedantic -Werror.
- `python3 tools/smoke.py`: separately compiled native race_core object, linked contract tests and CLI. **38 checks, 0 failures**; help / validate-demo returned success; unsupported `run` rejected with exit 2. Sample JSON syntax parsed by Python, not loaded by C++.
- `python3 tools/check_structure.py`: 14 direct core includes matched allowlist, local work-document and manifest evidence links resolved.
- CMake/CTest binaries absent in the preparation environment. CMakeLists and three-platform CI provided but generation, CTest and Windows/macOS runs were **not executed** here.
- No race physics, deterministic replay, database integration or World integration tested; not yet implemented.

These results demonstrate a limited P0 portable build path and contract checks, not successful execution of a race.

# S0 + P1 verification report — 2026-12-21

Scope: lane model input (schema 2), ruleset, JSON adapter, P1 RaceSession with scripted pace.

- Toolchains: GCC 13.3.0 and Clang (Ubuntu 24.04), C++20, `-Wall -Wextra -Wpedantic -Werror`; CMake 3.28.3.
- `ctest`: 10/10 passed with GCC (Debug) and Clang (Debug), and with GCC Release. Contract tests 48 checks, session tests 50 checks, JSON adapter tests 17 checks, plus CLI tests (help, validate demo, validate files of schema 1 and 2, run file, run demo, usage error).
- Core-only build with `-DRACE_BUILD_CLI=OFF -DBUILD_TESTING=OFF -DRACE_BUILD_JSON=OFF` passed. `tools/check_structure.py` passed (64 direct core includes). `tools/smoke.py` passed.
- Evidence in tests: finish time of a single crew equals the hand calculation within 1 µs; inner lane wins at equal pace; no overlap in lane at any tick of the demo race; turn speed within the corner limit plus one tick of braking; same digest on replay, with advance in chunks of 1 and 7 ticks, and with reversed entry order; shared first place then third; tick guard faults without an outcome; dt 0.1 s vs 0.05 s finish times within 0.3 s.
- `race-cli run-demo` gave the same digest in Debug and Release GCC builds on this machine (90efacc1e4909948 before the review fixes). Windows/macOS CI and other compilers' digests were not run here.
- Not tested because not implemented: lane changes, contacts, Stamina, decisions, injuries, checkpoint.

## Review fixes — 2026-12-21
An independent review session (no shared context) checked commit eea521c: it rebuilt with GCC and Clang, ran the tests and a 400-race property fuzz (no hang, crash, overlap, corner-limit breach or order dependence). Fixed findings: adapter crash on out-of-range numbers, schema 1 inputs carrying schema 2 geometry, braking for a turn after the finish line, duplicate JSON keys, wrong tick on completed/faulted, finished crew speed and follower overlap on the finish tick, zero tie window, partly checked ruleset and pace files, create-time issue paths and codes, unbounded outer-lane length, writer exceptions on invalid UTF-8, missing tests, exact exit code for CLI usage errors, and `-Werror` in CI (`RACE_WARNINGS_AS_ERRORS`). Also decided: an input naming another ruleset is an error; front-row crews get `section_entered` at the start.
After the fixes: ctest 11/11 with GCC and Clang (`-DRACE_WARNINGS_AS_ERRORS=ON`); contract 51, session 65, JSON adapter 23 checks; core-only build, structure guard and smoke passed. `run-demo` digest is now 39609b907cac20cd (behaviour changed: front-row section events, finish stop).

## P2 lanes and incidents — 2026-12-21
Scope: lane changes (careful and forced), passing, side/rear/merge/obstacle contacts, loss of control with a slide, wrecks as debris, narrow sections; every on-track decision as a named check point behind IRaceChecks with the StubRaceChecks default (ADR-0010). Chance fields were removed from the ruleset.
- ctest 11/11 with GCC 13.3 and Clang, `-DRACE_WARNINGS_AS_ERRORS=ON`; session 120 checks; core-only build (`-DRACE_BUILD_JSON=OFF`) passed; structure guard (77 direct core includes) and smoke passed.
- Evidence in tests: two one-lane steps reach lane 2 in the ruleset duration; careful change refused beside a crew; a refused attempt is retried after the retry delay; fast crew passes after moving out with no overlap in the shared lane; a changing crew holds back the crew behind on the target lane; forced entry gives one side contact or a clean back-off; a merge gives one merge contact and exactly one crew in the lane, both yield when told to, a clean pullback is `lost_merge`; loss of control lasts the answered time and ends in wreck or regain; a crew that saw debris steers around it and one that did not hits it; a crew moves in before a narrowing, stops and waits when it cannot, and wrecks when late; replay, chunking and entry order keep the digest in lane-change and incident scenarios; the check points asked match each scenario.
- `race-cli run-demo` digest aa2bb1738c738ef9 (digest now covers the new state).
- Not tested because not implemented: decision rules behind the checks (P2D), Stamina, injuries, checkpoint.

## P2 review fixes — 2026-12-21
An independent review session (no shared context) checked commits bcb9042 and 5ea5253: GCC and Clang with `-Werror`, core-only, smoke, and a fuzz of about 1,100 generated races (also under ASan/UBSan). Replay was identical everywhere. Fixed findings:
- two crews could end up overlapping in one lane: a newly started change or slide is always checked again (contact memory now holds both crews' manoeuvre counters and the lane), a refused change waits for the retry delay, and following looks past a crew that is only alongside;
- rear contact on catching up depended on the tick phase: crews now brake in time for a slower crew ahead, and a rear contact happens only when braking at the ruleset rate cannot get down to the leader's speed;
- one contact per pair per tick; debris never counts as the crew that ran in; side severity no longer counts the speed twice; crews inside a new wreck's footprint run into it;
- a loss-of-control duration is clamped (no overflow); speed falls toward a share of the speed when control was lost;
- debris beyond the finish line on the last lap is ignored; a crew sliding into a closed lane wrecks at the narrowing; a careful change into a lane that closes before the change is done is refused (`lane_closing`);
- finishing ends a loss of control; check answers outside an enum are handled; contacts carry the incident of their check; tiny negative speeds clamped; digest covers the decision and contact memory state; doc and CLI help fixes.
New tests: a generated-race sweep (200 races: no overlap in a lane outside side contacts, finite speeds, replay in one chunk), catch-up at dt 0.1 and 0.05 s, the stub's answers, a huge loss duration, `lane_closing`, side debris. A 1,500-race run of the sweep found no overlap.
After the fixes: ctest 11/11 with GCC and Clang (`-DRACE_WARNINGS_AS_ERRORS=ON`); session 129 checks; core-only build, structure guard and smoke passed; `run-demo` digest e589600a854422b0. Open for the owner: debris across every lane (today a stall until the tick guard), where debris lies relative to the wreck, regaining control in which lane, and the other questions in the P2 report.

## P2 owner answers and P3 actors and performance — 2026-12-21
- P2 answers: SlideContact check, a crew stays in the lane it slid into, behaviour numbers as formulas behind IRaceFormulas (ADR-0011).
- P3: schema 3 actors and equipment, crew capability, corner handling, Stamina from load, equipment wear (ADR-0012).
- Evidence (tests): see ADR-0012 verification; session 146 checks, contracts 63, JSON adapter 31 (before the review fixes); ctest 13/13 with GCC and Clang (`-DRACE_WARNINGS_AS_ERRORS=ON`); core-only build, structure guard and smoke passed; `run-demo` digest 90a31957048df121.

## P3 review fixes — 2026-12-21
An independent review session (own clone at 655f85e) rebuilt with GCC, Clang, Release, core-only and sanitizers and fuzzed about 2,600 generated schema 3 races: Stamina and condition stayed in range and never rose, speeds stayed finite, replay held across chunking and entry order, the JSON round trip held. Fixed findings:
- regaining control could settle two crews on one slot: new RegainLane check, crews regaining in the same tick are judged where they will settle, and a crew settles only into a free slot;
- schema 3 keys were accepted in schema 1/2 files; component parameters now come from a known list with ranges per kind;
- a missing skill counted as 1 (untrained) instead of average; the average horse's top speed (`horseTopSpeedMps`, 15.5) is now below the hard guard so better horses can be faster;
- non-finite formula answers no longer reach speeds; capability is computed before the first tick; Stamina is charged only for the distance actually run; slide contacts carry their loss-of-control incident; inline baseline numbers moved into FormulaSettings; per-tick allocations removed;
- tests: a use-after-free in a test helper, the seed series (seeds change nothing yet) replaced by a series over horse strength, new tests for regaining into a taken lane, unknown component parameters and schema 3 keys in a schema 2 file; docs updated.
After the fixes: ctest 13/13 with GCC and Clang (`-DRACE_WARNINGS_AS_ERRORS=ON`); session 148, contracts 66, JSON adapter 33 checks; core-only build, structure guard and smoke passed; `run-demo` digest 5e073eb8a92f6e2a.

## P4 decisions and commands — 2026-12-21
- Action catalogue, utility, UtilityPolicy and GreedyPolicy, horse reactions with CrewDynamics, race states, schema 4 plans and relationships, player commands with waiting_for_input, signals, journal, trace (ADR-0013).
- Random draws of decisions are keyed by the crew's decision count, not the tick: the dt-sensitivity test (dt 0.1 s vs 0.05 s) failed with tick keys and passes with decision keys.
- Horse reactions run with every policy, so P1–P3 scenarios now include them; with the starter weights the horses almost always obey and the earlier tests pass unchanged.
- Evidence (tests): session 148, decisions 62, contracts 76, JSON adapter 52 checks; ctest 21/21 with GCC (Debug) and Clang (Release), both `-DRACE_WARNINGS_AS_ERRORS=ON`; core-only build 3/3; structure guard and smoke passed; `run-demo` digest a74fdbdc92f64408; the player journal fixture replays with the digest of the `play` run that recorded it.

## P4 review fixes — 2026-12-21
An independent review session (own clone at 0ae55ba) rebuilt with GCC, Clang, Release, core-only and ASan/UBSan, and probed chunk sizes, entry order, mixed player/AI races with random answers, signals and garbage commands over 30 seeds, and parity with signals. Fixed findings:
- a signal sent during a pause to a crew that finished (or a race that ended) in that tick was journalled but never applied, so replay rejected it: signals are now journalled when they take effect;
- a catalogue without a requirement-free driver action could leave a player crew waiting forever: such a catalogue is now invalid;
- RaceStateStart answers are clamped like updates; a non-finite factor value counts as 0;
- `already_answered` is reachable after the last answer; control focus no longer compounds through the non-finite fallback; effect values have per-kind ranges (pace 0..1.5, others 0..1); an unknown actor is not counted as a horse; `IssueCode` values of P3 and earlier keep their numbers;
- CLI: a signal placed after its tick's answers is an error, `play --commands` is a usage error; catalogue issue paths are JSON pointers and command order errors give the file line; a new ctest plays a race from an answers file and requires the replay to give the same outcome and journal; RACE_API notes that horse reactions now modulate scripted races and that the journal stores no policy or seed.
After the fixes: ctest 23/23 with GCC (Debug) and Clang (Release), `-DRACE_WARNINGS_AS_ERRORS=ON`; core-only 3/3; session 148, decisions 70, contracts 76, JSON adapter 52 checks; structure guard and smoke passed; `run-demo` digest a74fdbdc92f64408.

## P5 aggression, failures, injuries — 2026-12-21
- Aggression actions (cut_in, press, strike) with the Aggression check, component failures, injury catalogue with InjuryRisk and the Injury check, death by a chain (FatalityRisk, FatalOutcome), DNF rules and outcome facts (ADR-0014). Harm resolves at the end of the tick.
- Earlier scenarios keep passing: the starter weights rarely pick an aggressive action, and default contacts stay under the starter injury risks; `run-demo` digest changes to 84ca84c9183d1848 because the catalogue gained actions (their utilities enter the draws).
- Evidence (tests): session 148, decisions 70, incidents 244 (most are per-actor range checks in a seed sweep), contracts 76, JSON adapter 56 checks; ctest 26/26 with GCC (Debug) and Clang (Release), `-DRACE_WARNINGS_AS_ERRORS=ON`; core-only 4/4; structure guard and smoke passed.

## P5 review fixes — 2026-12-21
An independent review session (own clone at de206ee) rebuilt with GCC, Clang, Release, core-only and ASan/UBSan, and swept 80 seeds with player crews, random withdrawals, aggressive catalogues, injury and failure settings and chunk sizes 1..10⁶: digests and journal replays matched, event times never decreased. Fixed findings:
- a wreck made by an injury at the end of the tick lost its contact marks, so a crew inside its footprint touched it again next tick (second incident, second harm): harm now resolves before the touch maps are merged; a test reproduces the case and fails on the old order;
- a death in an already incapacitated crew kept DNF injury; a cut whose lane change went the other way was still reported; a wreck's injury roll used a stale severity (now its own incident's);
- harm skips crews that finished or withdrew; an infinite formula answer counts as the largest risk; the aggression event names the lane on the attacker's side; the rival_beside key agrees with its requirement during a lane change; injury factors floored at 0.2; duplicate injury roles rejected and optional injury fields documented; tests for the cut direction, death after incapacitation, and a pressing player crew with a withdrawal replayed from its journal.
After the fixes: ctest 26/26 with GCC (Debug) and Clang (Release), `-DRACE_WARNINGS_AS_ERRORS=ON`; core-only 4/4; session 148, decisions 70, incidents 257, contracts 76, JSON adapter 56 checks; `run-demo` digest 84ca84c9183d1848.

## Owner answers to the P3 questions — 2026-12-22
- Dodging a slide costs speed (DodgeSpeed formula, event `dodged`); driver Stamina is spent on the reins, manoeuvres and slides, never recovers, and at zero the ExhaustionPenalty formula cuts the crew's capability; tired-horse effort stays measured against the current top speed; a skills proposal (docs/contracts/SKILLS_PROPOSAL.md) waits for the formula stage.
- Evidence: ctest 26/26 (GCC and Clang); `run-demo` digest 10d4a7d10cd5b7e8 (driver Stamina now changes with load); incidents 263 checks with new tests for the dodge, the reins, manoeuvres and exhaustion.

## P6 replay, checkpoint, batch, fake world — 2026-12-22
- Fingerprints and policy IDs; one journal replay used by `run --commands`, replay records and resume; checkpoint by re-simulation (journal, pending signals, digest) with refusals for any difference; batch over seeds with a per-crew summary; fake world adapter with snapshot, reserve, idempotent commit, conflict, stale revision, rollback and abort (ADR-0015). Race behaviour is unchanged: `run-demo` digest stays 10d4a7d10cd5b7e8.
- Evidence (tests): integration 52 checks (resume at ticks 1, 57, 200, 431 and inside a pause with a pending signal equals the uninterrupted race; batch equals single runs; fake world cases), JSON adapter 66, CLI: resume equals the full run, a record replays to its digest, batch and refusals; ctest 33/33 (GCC Debug). A resume re-runs the race in about 30 ms (debug build); a batch of 100 races of oval_v4 takes about 2 s (debug build): 100 completed, 30 injuries, no deaths.

## P6 review fixes — 2026-12-22
An independent review session (own clone at 62a6cd0) rebuilt with GCC, Clang Release, ASan/UBSan and core-only, ran smoke and the structure guard, and probed resume after every tick. Fixed findings:
- resume refused a valid checkpoint when a signal sent in a pause was for a crew that stopped racing (or the race ended) in the rest of that tick: pending signals are now restored as they were accepted, and dropped at the next tick start as in the uninterrupted race; a test checkpoints every such tick;
- checks, formulas and session options were not part of a checkpoint: `checksId`, `formulasId` and `settingsId` now are, in checkpoints and replay records;
- a tampered checkpoint could give a wrong session: a pending digest covers the answers of the paused tick and the pending signals, pending signals must be signals of this race due at the next tick start, and every journal entry must be used;
- `race-cli replay` crashed on an empty policy; empty `kind` and `policy` are now rejected;
- the fake world applied injuries to characters outside the snapshot (and threw for unknown ones): injuries and deaths are now checked like actors, deaths from the outcome mark the character dead, and the failure hook is spent by the call it was armed for;
- low: the replay tick guard saturates; seeds and `--stop-at` are plain decimal numbers (no sign, spaces or trailing text; a range ending at the largest seed ends); the scripted policy ID uses number bits and length-prefixed strings; fingerprints count every list; the batch summary lists every crew in first place (`winners`, empty when nobody finished); resume skips the checkpoint's part of a full journal also for a checkpoint in a pause; tests for the summary values, refusals and the CLI fixture order.
After the fixes: ctest 39/39 with GCC (Debug), Clang (Release, warnings as errors) and ASan/UBSan; core-only 5/5; integration 70 and JSON adapter 70 checks; smoke and structure guard passed; `run-demo` digest 10d4a7d10cd5b7e8.

## Owner answers to the P4/P5 questions — 2026-12-22
- Horses decide on their own between the driver's decisions (HorseInitiative check, event `horse_initiative`); without the driver the horses run on (RiderlessRun formula, `crew_riderless`) and leave the track with no debris (`crew_left_track`); owner signals last until cancelled (ADR-0016).
- `run-demo` digest dd27f7b455105987 (the digest now covers horse reactions and riderless state); incidents 277 checks.
- No-context review of these changes and of the P3 answers (7dfef60): no high findings. Fixed: a riderless crew's DNF reason (the driver's injury or death) was overwritten by a later withdrawal or wreck; a riderless crew still spent driver Stamina and could become exhausted; a crew that left the track at the line could still be hit from behind and harmed; the riderless flag stayed on a wrecked or withdrawn crew; CheckCrew gains `riderless`; tests now show that horses never start a lane change on their own (a driver who never changes lanes) and that driver Stamina stays at zero; docs on the exhaustion ramp and event schema 4. After the fixes: ctest 39/39 (GCC, Clang Release, ASan/UBSan), incidents 280 checks.

## After the merge — 2026-12-22 (ADR-0017)
- main 9e68e8d: the visualization branch (V0–V6 on top of S0–P6 and ADR-0016) with the race branch merged; its first CI run failed on Windows (MSVC C4459, a test counter named `checks`); the counters are renamed and CI runs on Linux only (owner); an AppImage workflow builds the Linux x64 image on every push to main.
- RaceStoppage check and outcome `result`; JSON5 input; bounded live recording with Save to disk.
- Evidence: ctest 54/54 (GCC, warnings as errors); incidents 287 and JSON adapter 84 checks; protocol package 58 Dart tests; `dart analyze` clean; branch CI (native build, AppImage) green before the merge.
- `run-demo` digest 114356fb6bb51e9f (the digest covers the race result and the still time; the stub settings id covers `raceStoppageStillUs`). Checkpoints and records made earlier report checkpoint_mismatch.
- Review (no context): 1 high, 2 medium, 9 low; all fixed (ADR-0017, Review). After the fixes: ctest 54/54 (GCC, warnings as errors); incidents 290 and JSON adapter 97 checks; protocol package 59 Dart tests, app 34; `dart analyze` clean. Live memory measured at about 4.8 bytes per stream byte (AOT, demo race stream), so the estimate uses 5.

