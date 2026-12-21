#!/usr/bin/env python3
"""Fallback local smoke for GCC/Clang when CMake is unavailable.

Does not prove CMake generation, CTest setup or portability. Builds the core,
the scripted policy, the JSON adapter (vendored header), all tests and the CLI.
"""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CXX = shlex.split(os.environ.get("CXX", "c++"))
FLAGS = ["-std=c++20", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-I", str(ROOT / "include")]
CORE = ["validate", "rules", "random", "track_model", "kinematics", "checks", "formulas", "session"]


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
        policies = out / "scripted.o"
        run(CXX + FLAGS + ["-c", ROOT / "src/policies/scripted.cpp", "-o", policies])
        adapter = out / "race_json.o"
        json_flags = ["-I", ROOT / "adapters/race_json/include", "-isystem", ROOT / "third_party"]
        run(CXX + FLAGS + json_flags + ["-c", ROOT / "adapters/race_json/src/race_json.cpp", "-o", adapter])
        fixtures = ["-I", ROOT / "fixtures"]
        run(CXX + FLAGS + fixtures + [ROOT / "tests/contracts_test.cpp", *objects, "-o", out / "contracts"])
        run(CXX + FLAGS + fixtures + [ROOT / "tests/session_test.cpp", *objects, policies, "-o", out / "session"])
        run(CXX + FLAGS + fixtures + json_flags + [f"-DCHARIOT_SOURCE_DIR=\"{ROOT}\"", ROOT / "tests/json_test.cpp",
            adapter, policies, *objects, "-o", out / "json"])
        run(CXX + FLAGS + fixtures + json_flags + [ROOT / "apps/race_cli/main.cpp", adapter, policies, *objects,
            "-o", out / "race-cli"])
        for test in ("contracts", "session", "json"):
            run([out / test])
        cli = out / "race-cli"
        run([cli, "--help"])
        run([cli, "validate-demo"])
        run([cli, "validate", ROOT / "fixtures/lanes/oval_v2.json"])
        run([cli, "run", ROOT / "fixtures/lanes/oval_v2.json", "--rules", ROOT / "fixtures/rules/baseline.json",
             "--script", ROOT / "fixtures/lanes/oval_script.json", "--out", out / "outcome.json"])
        run([cli, "run"], expected=2)
    print("Native smoke passed (CMake not exercised).")


if __name__ == "__main__":
    main()
