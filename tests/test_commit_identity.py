"""Compile and execute exact commit metadata without ESPHome or entities."""

from __future__ import annotations

import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main() -> None:
    """Compile and execute exact commit metadata checks without ESPHome."""
    build = ROOT / "tests/.esphome/commit-identity"
    build.mkdir(parents=True, exist_ok=True)
    binary = build / "checks"
    subprocess.run(
        [
            "g++",
            "-std=c++17",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-I" + str(ROOT / "components/zehnder_comfoair_q"),
            str(ROOT / "tests/commit_identity_checks.cpp"),
            "-o",
            str(binary),
        ],
        check=True,
    )
    subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
