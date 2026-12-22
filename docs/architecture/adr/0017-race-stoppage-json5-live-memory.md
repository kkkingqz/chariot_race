# ADR 0017 — Race stopped by a crash, JSON5 input, bounded live recording
Status: accepted-for-prototype
Date: 2026-12-22

## Context and evidence
Owner answers of 2026-12-22 to the list of open items after P6 and the merge:
5. Debris on every lane: "the race ends with the result 'not finished because of a crash'" (it used to fault on the tick guard).
7. JSON5 input: "do it".
10. The live recording grew without bound: "keep it in RAM up to 2000 MB; past that, drop the oldest (option 1); a separate 'save to disk' button."
11. Builds: "Linux only for now" (CI runs on Linux only).
14. Releases: "the next ones are built by CI on push to main".
3. The two-crews-into-one-lane scheme stays as it is (ADR-0010 steps).
Owner rules of 2026-12-21 still apply: a decision is a named check with a stub (ADR-0010).

## Decision
- **RaceStoppage check** (IRaceChecks): at the end of each tick, when every crew still racing stands still (speed 0, in control, not changing lanes), the session asks whether the race stops, with how long they have stood still, how many crews race (and how many of them are riderless) and how many wrecks lie on the track. The session does not work out whether the debris really blocks every lane; that judgement belongs to the check. Stub: stop once there is debris and everyone stood still for 5 s (`raceStoppageStillUs`). On a stop the crews still racing become DNF `race_stopped` (a riderless crew keeps its driver's injury or death), event `race_stopped` (reason crash, race-wide) comes before `completed`, the race completes with places for the crews that finished, and the outcome carries `result: stopped_by_crash` (otherwise `finished`). Outcome schema 3, event schema 5. A race that never stands still still faults on the tick guard.
- **JSON5** (JSON adapter): every file the adapter reads (inputs, rulesets, scripted plans, catalogues, checkpoints, replay records) may be JSON5: comments, trailing commas, unquoted keys, single-quoted strings, string escapes such as `\x41`, `\v`, `\0` and line continuations, hex numbers, a leading or trailing decimal point and a plus sign. A number must not run into the next token (`2+3`, `0x4.5` are refused), and a trailing comma needs a value before it (`[,]` is refused). The text is rewritten to strict JSON first, so strict fields, duplicate keys and ranges are checked as before; `Infinity` and `NaN` are refused because no field may be non-finite. Command journals stay JSONL. Writers keep writing strict JSON.
- **Bounded live recording** (viewer, race_presentation_protocol): a live recording keeps snapshots and effects until their estimated memory (five bytes per stream character kept: the line and the parsed frame; measured at about 4.8 on the demo race stream in an AOT build) passes the limit, then lets the oldest go down to 90% of it, always keeping the newest snapshot; the viewer's limit is 2000 MiB. The status line says how many frames were let go. A **Save to disk** button writes the frames kept as a race-presentation/1 stream (begin, snapshots and effects in arrival order, end if it came) that the viewer opens again; it writes line by line, flushing every 2000 lines, so the stream is never copied into one string.
- **CI**: the native build runs on Linux only; a second workflow builds the Linux x64 AppImage (tools/build_appimage.sh) on every push to main on Ubuntu 22.04 (glibc 2.35, so the image runs on that or newer) and keeps it as a downloadable workflow artifact for 90 days. Publishing a GitHub Release stays a manual step.

## Alternatives
Stopping the race at once when debris covers every lane: a crew may still be braking or a lane may clear when a riderless crew leaves; waiting until everyone stands still is safer and the check can be tuned. A full JSON5 parser library: a small rewriter keeps nlohmann and its strict checks. Writing the whole live stream to disk (option 2) or thinning old frames: the owner chose memory with a limit and an explicit save.

## Contract/version impact
IRaceChecks gains `raceStoppage`; StubCheckSettings `raceStoppageStillUs`; DnfReason `race_stopped`; RaceOutcome `result` (RaceResult); outcome schema 3; event schema 5 (`race_stopped`); RecordingView gains `trimmed` and `streamLines()` (`toJsonl()` as an extension); RaceStoppageCheck carries `riderlessCrews`; `LiveRecording.listen(..., memoryLimitBytes:)`.

## Verification
tests/incidents_test.cpp (two wrecks across both lanes: the crew behind stands still, a spy check sees the still time count from the first still tick and grow every tick, the race stops on the first ask with 5 s, with `stopped_by_crash`, the same with chunks of 7 ticks, and the crew behind is DNF race_stopped; a calm race is `finished`); tests/json_test.cpp (the JSON5 fixture fixtures/lanes/oval_v4.json5 equals oval_v4.json; each JSON5 feature; Infinity, NaN, unclosed comments, raw line breaks, bare words, numbers running into the next token and `[,]` refused; Unicode spaces and a raw U+2028 accepted; duplicate keys still refused); viewer/packages/race_presentation_protocol/test/live_test.dart (save writes a stream that reads back the same; a memory limit lets the oldest frames go and keeps the newest, and the rest still reads as a valid stream; effects after the newest snapshot are let go too).

## Review — 2026-12-22
A no-context review found one high issue (a JSON5 number could run into the next token: `2+3` was read as 23, `0x4.5` as 40.5), two medium ones (the memory estimate was about 45% low; Save to disk built the whole stream as one string on the UI isolate) and low ones (`[,]` accepted, a backslash before a raw control character, U+2028 in strings and other Unicode spaces refused, effects after the newest snapshot never trimmed, the stop test did not check the still window, the check's comment overstated what it knows, the digest change undocumented, the AppImage built on the newest runner). All fixed as described above. `run-demo` digest is now 114356fb6bb51e9f (the digest covers `result` and the still time, and the stub settings id covers `raceStoppageStillUs`), so checkpoints and records made before ADR-0017 report checkpoint_mismatch.
