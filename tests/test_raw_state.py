"""Compile and run the pure shared raw-state store checks with a host compiler.

This test intentionally does not import or build ESPHome: the store header must
stay a standalone, explicitly selected, exact-value contract consuming the shared
P2 representation definitions with no sensor, clock, logging or CAN dependency.
The checks also include the migrated P4 selected-PDO policy/identity coverage.
See tests/test_startup.py for the real ESPHome host runtime that exercises the
selected PDO receive/store/serve path.
"""

from __future__ import annotations

import shutil
import subprocess
import sys
from collections.abc import Sequence
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tests/.esphome/raw-state"
COMPONENTS = ROOT / "components/zehnder_comfoair_q"


def run(command: Sequence[str]) -> None:
    """Print and execute one checked subprocess command."""
    print("+", " ".join(str(part) for part in command), flush=True)
    subprocess.run(command, check=True)


def main() -> None:
    """Compile the pure raw-state store checks and run the resulting host binary."""
    compiler = shutil.which("g++")
    if compiler is None:
        sys.exit("g++ is required for the pure raw-state store checks")
    BUILD.mkdir(parents=True, exist_ok=True)
    executable = BUILD / ("raw_state_checks.exe" if sys.platform == "win32" else "raw_state_checks")
    run(
        [
            compiler,
            "-std=c++20",
            "-Wall",
            "-Wextra",
            "-Werror",
            f"-I{COMPONENTS}",
            str(ROOT / "tests/raw_state_checks.cpp"),
            "-o",
            str(executable),
        ]
    )
    run([str(executable)])
    print("PASS: pure raw-state store checks", flush=True)


if __name__ == "__main__":
    main()
