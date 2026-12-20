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
        presentation = out / "presentation.o"
        run(CXX + FLAGS + ["-c", ROOT / "src/presentation/presentation.cpp", "-o", presentation])
        jsonl = out / "jsonl_presenter.o"
        adapter_include = ["-I", ROOT / "adapters/presentation_jsonl/include"]
        run(CXX + FLAGS + adapter_include + ["-c", ROOT / "adapters/presentation_jsonl/src/jsonl_presenter.cpp", "-o", jsonl])
        for src, name, objects in [("tests/contracts_test.cpp", "race-contract-tests", [core]),
                                   ("tests/presentation_test.cpp", "race-presentation-tests", [jsonl, presentation, core]),
                                   ("apps/race_cli/main.cpp", "race-cli", [jsonl, presentation, core])]:
            run(CXX + FLAGS + adapter_include + ["-I", ROOT / "fixtures", ROOT / src, *objects, "-o", out / name])
        run([out / "race-contract-tests"])
        run([out / "race-presentation-tests"])
        run([out / "race-cli", "--help"])
        run([out / "race-cli", "validate-demo"])
        run([out / "race-cli", "run"], expected=2)
        demo = out / "present-demo.jsonl"
        run([out / "race-cli", "present-demo", "--out", demo])
        if demo.read_bytes() != (ROOT / "fixtures/presentation/scripted_demo.jsonl").read_bytes():
            raise SystemExit("present-demo output differs from fixtures/presentation/scripted_demo.jsonl")

    # Check syntax only: current C++ CLI has no external JSON adapter.
    json.loads((ROOT / "fixtures/minimal_race_input.json").read_text(encoding="utf-8"))
    for line in (ROOT / "fixtures/presentation/scripted_demo.jsonl").read_text(encoding="utf-8").splitlines():
        json.loads(line)
    print("Native smoke passed (CMake not exercised; fixture JSON syntax checked).")

if __name__ == "__main__":
    main()
