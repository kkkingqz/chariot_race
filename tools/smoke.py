#!/usr/bin/env python3
"""Fallback local smoke for GCC/Clang when CMake is unavailable.

Does not prove CMake generation, CTest setup or portability. Builds the core,
the scripted policy, the JSON adapter (vendored header), all tests and the CLI.
"""
from pathlib import Path
import json
import os
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CXX = shlex.split(os.environ.get("CXX", "c++"))
FLAGS = ["-std=c++20", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-I", str(ROOT / "include")]
CORE = ["validate", "actions", "injuries", "replay", "rules", "random", "track_model", "kinematics", "checks", "formulas", "session"]


def run(args, *, expected=0):
    proc = subprocess.run([str(x) for x in args], cwd=ROOT)
    if proc.returncode != expected:
        raise SystemExit(f"Unexpected exit ({proc.returncode}; expected {expected}): {args}")


def main():
    with tempfile.TemporaryDirectory(prefix="race-smoke-") as temp:
        out = Path(temp)
        objects = []
        for name in CORE:
            obj = out / f"{name}.o"
            run(CXX + FLAGS + ["-c", ROOT / "src/core" / f"{name}.cpp", "-o", obj])
            objects.append(obj)
        policy_objects = []
        for name in ("scripted", "utility"):
            obj = out / f"{name}.o"
            run(CXX + FLAGS + ["-c", ROOT / "src/policies" / f"{name}.cpp", "-o", obj])
            policy_objects.append(obj)
        world = out / "world_fake.o"
        run(CXX + FLAGS + ["-c", ROOT / "src/world_fake/world.cpp", "-o", world])
        roster = out / "roster.o"
        run(CXX + FLAGS + ["-c", ROOT / "src/roster/roster.cpp", "-o", roster])
        adapter = out / "race_json.o"
        json_flags = ["-I", ROOT / "adapters/race_json/include", "-isystem", ROOT / "third_party"]
        run(CXX + FLAGS + json_flags + ["-c", ROOT / "adapters/race_json/src/race_json.cpp", "-o", adapter])
        presentation = out / "presentation.o"
        run(CXX + FLAGS + ["-c", ROOT / "src/presentation/presentation.cpp", "-o", presentation])
        projection = out / "session_projection.o"
        run(CXX + FLAGS + ["-c", ROOT / "src/presentation/session_projection.cpp", "-o", projection])
        jsonl = out / "jsonl_presenter.o"
        jsonl_flags = ["-I", ROOT / "adapters/presentation_jsonl/include"]
        run(CXX + FLAGS + jsonl_flags + ["-c", ROOT / "adapters/presentation_jsonl/src/jsonl_presenter.cpp", "-o", jsonl])
        fixtures = ["-I", ROOT / "fixtures"]
        run(CXX + FLAGS + fixtures + [ROOT / "tests/contracts_test.cpp", *objects, "-o", out / "contracts"])
        run(CXX + FLAGS + fixtures + [ROOT / "tests/session_test.cpp", *objects, *policy_objects, "-o", out / "session"])
        run(CXX + FLAGS + fixtures + [ROOT / "tests/decisions_test.cpp", *objects, *policy_objects, "-o", out / "decisions"])
        run(CXX + FLAGS + fixtures + [ROOT / "tests/incidents_test.cpp", *objects, *policy_objects, "-o", out / "incidents"])
        run(CXX + FLAGS + fixtures + [ROOT / "tests/surfaces_test.cpp", *objects, *policy_objects, "-o", out / "surfaces"])
        run(CXX + FLAGS + fixtures + [ROOT / "tests/integration_test.cpp", world, *objects, *policy_objects,
            "-o", out / "integration"])
        run(CXX + FLAGS + fixtures + json_flags + [f"-DCHARIOT_SOURCE_DIR=\"{ROOT}\"", ROOT / "tests/json_test.cpp",
            adapter, roster, *policy_objects, *objects, "-o", out / "json"])
        run(CXX + FLAGS + json_flags + [f"-DCHARIOT_SOURCE_DIR=\"{ROOT}\"", ROOT / "tests/roster_test.cpp",
            adapter, roster, *policy_objects, *objects, "-o", out / "roster"])
        run(CXX + FLAGS + fixtures + jsonl_flags + [ROOT / "tests/presentation_test.cpp", jsonl, presentation, *objects,
            "-o", out / "presentation"])
        run(CXX + FLAGS + fixtures + jsonl_flags + [ROOT / "tests/projection_test.cpp", jsonl, presentation, projection,
            *policy_objects, *objects, "-o", out / "projection"])
        host = out / "game_host.o"
        run(CXX + FLAGS + json_flags + jsonl_flags + ["-ffp-contract=off", "-c", ROOT / "apps/race_cli/game_host.cpp",
            "-o", host])
        run(CXX + FLAGS + fixtures + json_flags + jsonl_flags + [ROOT / "apps/race_cli/main.cpp", host, adapter, roster, jsonl,
            presentation, projection, *policy_objects, *objects, "-o", out / "race-cli"])
        run(CXX + FLAGS + json_flags + jsonl_flags + ["-I", ROOT / "apps/race_cli", "-isystem", ROOT / "third_party",
            f"-DCHARIOT_SOURCE_DIR=\"{ROOT}\"", ROOT / "tests/game_host_test.cpp", host, adapter, roster, jsonl,
            presentation, projection, *policy_objects, *objects, "-o", out / "game_host"])
        for test in ("contracts", "session", "decisions", "incidents", "surfaces", "integration", "json", "roster", "presentation", "projection",
                     "game_host"):
            run([out / test])
        cli = out / "race-cli"
        run([cli, "--help"])
        run([cli, "validate-demo"])
        run([cli, "validate", ROOT / "fixtures/lanes/oval_v2.json"])
        run([cli, "run", ROOT / "fixtures/lanes/oval_v2.json", "--rules", ROOT / "fixtures/rules/baseline.json",
             "--script", ROOT / "fixtures/lanes/oval_script.json", "--out", out / "outcome.json"])
        run([cli, "run", ROOT / "fixtures/lanes/oval_v4_player.json", "--rules", ROOT / "fixtures/rules/baseline.json",
             "--policy", "utility", "--commands", ROOT / "fixtures/lanes/oval_v4_player_journal.jsonl",
             "--out", out / "outcome_p4.json"])
        player = [ROOT / "fixtures/lanes/oval_v4_player.json", "--rules", ROOT / "fixtures/rules/baseline.json",
                  "--policy", "utility", "--commands", ROOT / "fixtures/lanes/oval_v4_player_journal.jsonl"]
        stream = out / "present.jsonl"
        run([cli, "present", ROOT / "fixtures/lanes/oval_v4.json", "--policy", "utility", "--scope", "debug",
             "--every", "5", "--out", stream])
        for line in stream.read_text(encoding="utf-8").splitlines():
            json.loads(line)
        run([cli, "run", *player, "--record", out / "record.json"])
        run([cli, "replay", out / "record.json"])
        served = subprocess.run([str(cli), "serve", str(ROOT / "fixtures/roster/default_roster.json5"),
                                 "--relations", str(ROOT / "fixtures/roster/default_relations.json5"), "--rules",
                                 str(ROOT / "fixtures/rules/baseline.json")],
                                input=(ROOT / "fixtures/session/default_commands.jsonl").read_text(encoding="utf-8"),
                                capture_output=True, text=True, check=True)
        replies = [json.loads(line) for line in served.stdout.splitlines()]
        assert replies[0]["kind"] == "session.hello" and replies[-1] == {"kind": "session.accepted", "cmd": "quit"}
        assert not any(r["kind"] == "session.rejected" for r in replies)
        run([cli, "run", *player, "--stop-at", "300", "--checkpoint", out / "checkpoint.json"])
        run([cli, "resume", *player, "--checkpoint", out / "checkpoint.json", "--out", out / "outcome_resumed.json"])
        if (out / "outcome_p4.json").read_text() != (out / "outcome_resumed.json").read_text():
            raise SystemExit("resumed outcome differs from the full run")
        run([cli, "batch", ROOT / "fixtures/lanes/oval_v4.json", "--policy", "utility", "--seeds", "1..3"])
        run([cli, "run"], expected=2)
        demo = out / "present-demo.jsonl"
        run([cli, "present-demo", "--out", demo])
        if demo.read_bytes() != (ROOT / "fixtures/presentation/scripted_demo.jsonl").read_bytes():
            raise SystemExit("present-demo output differs from fixtures/presentation/scripted_demo.jsonl")
    print("Native smoke passed (CMake not exercised).")


if __name__ == "__main__":
    main()
