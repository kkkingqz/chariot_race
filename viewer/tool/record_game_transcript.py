#!/usr/bin/env python3
"""Records a race-session/1 transcript for the game window's tests (G4).

Runs `race-cli serve` on the default roster, starts the quick setup the
window picks (game/quick_setup.dart, seed 1), then plays: step 10, answer
the decision with the best-rated action, step 10 twice more. Writes one
JSON object per line: {"cmd": <command or null for hello>, "reply": [lines]}.

  python3 viewer/tool/record_game_transcript.py build/race-cli \
      viewer/apps/race_viewer/test/data/game_transcript.jsonl
"""
import json
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]


def quick_setup(roster, seed=1):
    race_type = next((r for r in roster["raceTypes"] if r["category"] == 2), roster["raceTypes"][0])
    per = race_type["category"]
    crews = min(len(roster["drivers"]), len(roster["horses"]) // per, len(roster["chariots"]),
                race_type.get("maxCrews", 6), 6)
    track = roster["tracks"][0]
    setup = {"kind": "race-setup", "schemaVersion": 1,
             "raceId": f"race.quick.{race_type['raceTypeId']}.{track['trackId']}",
             "raceTypeId": race_type["raceTypeId"], "trackId": track["trackId"], "seed": seed, "crews": []}
    for i in range(crews):
        crew = {"driverId": roster["drivers"][i]["characterId"],
                "horseIds": [roster["horses"][i * per + h]["characterId"] for h in range(per)],
                "chariotId": roster["chariots"][i]["chariotId"]}
        if i == 0:
            crew["controlMode"] = "player_driver"
        setup["crews"].append(crew)
    return setup


def main():
    cli, out = sys.argv[1], pathlib.Path(sys.argv[2])
    host = subprocess.Popen([cli, "serve", str(ROOT / "fixtures/roster/default_roster.json5"), "--rules",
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

    hello = host.stdout.readline().rstrip("\n")
    entries.append({"cmd": None, "reply": [hello]})
    send({"cmd": "start", "setup": quick_setup(json.loads(hello)["roster"])})
    reply = send({"cmd": "step", "ticks": 10})
    decision = next(m for m in reply if m["kind"] == "session.decision")
    best = max((o for o in decision["options"] if o["available"]), key=lambda o: o["utility"])
    send({"cmd": "action", "crewId": decision["crewId"], "value": best["actionId"]})
    for _ in range(2):
        send({"cmd": "step", "ticks": 10})
    host.stdin.close()
    host.wait()
    out.write_text("".join(json.dumps(e, ensure_ascii=False, separators=(",", ":")) + "\n" for e in entries),
                   encoding="utf-8")
    print(f"{out}: {len(entries)} exchanges")


if __name__ == "__main__":
    main()
