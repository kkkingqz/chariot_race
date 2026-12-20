#!/usr/bin/env python3
"""Fallback local smoke for GCC/Clang when CMake is unavailable.

Does not prove CMake generation, CTest setup, portability, or simulation logic.
Builds the same native core and contract tests (no external dependencies).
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
def run(args, *, expected=0):
    proc = subprocess.run([str(x) for x in args], cwd=ROOT)
    if proc.returncode != expected:
        raise SystemExit(f"Unexpected exit ({proc.returncode}; expected {expected}): {args}")

def main():
    with tempfile.TemporaryDirectory(prefix="race-smoke-") as temp:
        out = Path(temp)
        core = out / "validate.o"
        run(CXX + FLAGS + ["-c", ROOT / "src/core/validate.cpp", "-o", core])
        for src, name in [("tests/contracts_test.cpp", "race-contract-tests"),
                          ("apps/race_cli/main.cpp", "race-cli")]:
            run(CXX + FLAGS + ["-I", ROOT / "fixtures", ROOT / src, core, "-o", out / name])
        run([out / "race-contract-tests"])
        run([out / "race-cli", "--help"])
        run([out / "race-cli", "validate-demo"])
        run([out / "race-cli", "run"], expected=2)

    # Check syntax only: current C++ CLI has no external JSON adapter.
    json.loads((ROOT / "fixtures/minimal_race_input.json").read_text(encoding="utf-8"))
    print("Native smoke passed (CMake not exercised; fixture JSON syntax checked).")

if __name__ == "__main__":
    main()
