#!/usr/bin/env python3
"""Records race-session/1 transcripts for the game window's tests (G4).

Runs `race-cli serve` on the default roster and starts the quick setup the
window picks without asking (game/race_choice.dart RaceChoice.initial, seed 1). Two scenarios:
- short: step 10, answer the decision with the best-rated action, step 10
  twice more;
- full: "До решения" (steps of 50 until a decision) and the best-rated
  answer until the race ends, then a new race with the same setup.
Each file holds one JSON object per line: {"cmd": <command or null for
hello>, "reply": [lines]}.

  python3 viewer/tool/record_game_transcript.py build/race-cli viewer/apps/race_viewer/test/data
  python3 viewer/tool/record_game_transcript.py build/race-cli viewer/apps/race_viewer/test/data --check

--check records into a temporary folder and fails when a file differs (the
race or the host changed: record again and look at the tests).
"""
import json
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]


def quick_setup(roster, seed=1):
    race_type = next((r for r in roster["raceTypes"] if r["category"] == 2), roster["raceTypes"][0])
    per = race_type["category"]
    crews = min(len(roster["drivers"]), len(roster["horses"]) // per, race_type.get("maxCrews", 6), 6)
    # Chariots of parts (H2): the roster's parts of each kind in turn.
    def part(kind, i, which):
        parts = [c["typeId"] for c in roster.get("componentTypes", []) if c["kind"] == kind]
        if not parts:
            return ""
        n = len(parts)
        return parts[(i + which * (1 + i // n)) % n]
    track = roster["tracks"][0]
    def strip(value, prefix):
        return value[len(prefix):] if value.startswith(prefix) else value
    setup = {"kind": "race-setup", "schemaVersion": 1,
             "raceId": f"race.{strip(race_type['raceTypeId'], 'race.')}.{strip(track['trackId'], 'track.')}",
             "raceTypeId": race_type["raceTypeId"], "trackId": track["trackId"], "seed": seed, "crews": []}
    for i in range(crews):
        driver = roster["drivers"][i]["characterId"]
        name = driver[len("driver."):] if driver.startswith("driver.") else driver
        crew = {"crewId": f"crew.{name}" if name else f"crew.{i}", "driverId": driver,
                "horseIds": [roster["horses"][i * per + h]["characterId"] for h in range(per)],
                "frameTypeId": part("frame", i, 0), "runningGearTypeId": part("running_gear", i, 1),
                "harnessTypeId": part("harness", i, 2)}
        if i == 0:
            crew["controlMode"] = "player_driver"
        setup["crews"].append(crew)
    return setup


def record(cli, scenario):
    host = subprocess.Popen([cli, "serve", str(ROOT / "fixtures/roster/default_roster.json5"),
                             "--relations", str(ROOT / "fixtures/roster/default_relations.json5"), "--rules",
                             str(ROOT / "fixtures/rules/baseline.json")],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    entries = []

    def read_until_final():
        lines = []
        while True:
            line = host.stdout.readline().rstrip("\n")
            lines.append(line)
            kind = json.loads(line)["kind"]
            if kind in ("session.paused", "session.accepted", "session.rejected"):
                return lines

    def send(command):
        text = json.dumps(command, ensure_ascii=False, separators=(",", ":"))
        host.stdin.write(text + "\n")
        host.stdin.flush()
        reply = read_until_final()
        entries.append({"cmd": command, "reply": reply})
        return [json.loads(line) for line in reply]

    def answer(reply):
        decision = next(m for m in reply if m["kind"] == "session.decision")
        best = max((o for o in decision["options"] if o["available"]), key=lambda o: o["utility"])
        send({"cmd": "action", "crewId": decision["crewId"], "value": best["actionId"]})

    hello = host.stdout.readline().rstrip("\n")
    entries.append({"cmd": None, "reply": [hello]})
    setup = quick_setup(json.loads(hello)["roster"])
    send({"cmd": "start", "setup": setup})
    if scenario == "short":
        answer(send({"cmd": "step", "ticks": 10}))
        for _ in range(2):
            send({"cmd": "step", "ticks": 10})
    else:
        while True:
            reply = send({"cmd": "step", "ticks": 50})
            reason = reply[-1].get("reason")
            if reason == "decision":
                answer(reply)
            elif reason in ("completed", "faulted"):
                break
        send({"cmd": "start", "setup": setup})
    host.stdin.close()
    host.wait()
    return "".join(json.dumps(e, ensure_ascii=False, separators=(",", ":")) + "\n" for e in entries)


FILES = {"short": "game_transcript.jsonl", "full": "game_full_transcript.jsonl"}


def main():
    cli, folder = sys.argv[1], pathlib.Path(sys.argv[2])
    check = "--check" in sys.argv[3:]
    stale = []
    for scenario, name in FILES.items():
        text = record(cli, scenario)
        path = folder / name
        if check:
            if not path.exists() or path.read_text(encoding="utf-8") != text:
                stale.append(name)
        else:
            path.write_text(text, encoding="utf-8")
            print(f"{path}: {text.count(chr(10))} exchanges")
    if stale:
        raise SystemExit("stale transcripts (record them again): " + ", ".join(stale))


if __name__ == "__main__":
    main()
