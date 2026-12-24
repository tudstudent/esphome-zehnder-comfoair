"""Compile and run the pure selected-PDO pipeline checks with a host compiler.

This test intentionally does not import or build ESPHome: the pipeline header must
stay a standalone definition/selection/decode/store contract with no entity,
clock, logging or CAN dependency. See tests/test_startup.py for the real ESPHome
host runtime that exercises the production receive/serve path.
"""

from __future__ import annotations

import shutil
import subprocess
import sys
from collections.abc import Sequence
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tests/.esphome/pdo-pipeline"
COMPONENTS = ROOT / "components/zehnder_comfoair_q"


def run(command: Sequence[str]) -> None:
    """Print and execute one checked subprocess command."""
    print("+", " ".join(str(part) for part in command), flush=True)
    subprocess.run(command, check=True)


def main() -> None:
    """Compile the pure pipeline checks and execute the resulting binary."""
    compiler = shutil.which("g++")
    if compiler is None:
        sys.exit("g++ is required for the pure selected-PDO pipeline checks")
    BUILD.mkdir(parents=True, exist_ok=True)
    executable = BUILD / ("pdo_pipeline_checks.exe" if sys.platform == "win32" else "pdo_pipeline_checks")
    run(
        [
            compiler,
            "-std=c++20",
            "-Wall",
            "-Wextra",
            "-Werror",
            f"-I{COMPONENTS}",
            str(ROOT / "tests/pdo_pipeline_checks.cpp"),
            "-o",
            str(executable),
        ]
    )
    run([str(executable)])
    print("PASS: pure selected-PDO pipeline checks", flush=True)


if __name__ == "__main__":
    main()
