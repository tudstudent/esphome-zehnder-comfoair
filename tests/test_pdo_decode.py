"""Compile and run the pure representation and RMI wire codec checks.

This test intentionally does not import or build ESPHome: the shared codec
headers must stay standalone exact wire contracts. See tests/test_startup.py for
the full ESPHome host runtime that exercises the migrated selected-PDO and
command sender paths.
"""

from __future__ import annotations

import shutil
import subprocess
import sys
from collections.abc import Sequence
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tests/.esphome/pdo-decode"
COMPONENTS = ROOT / "components/zehnder_comfoair_q"
CHECKS = (
    ("pdo_decode_checks", "tests/pdo_decode_checks.cpp", "representation checks"),
    ("rmi_codec_checks", "tests/rmi_codec_checks.cpp", "RMI wire codec checks"),
)


def run(command: Sequence[str]) -> None:
    """Print and execute one checked subprocess command."""
    print("+", " ".join(str(part) for part in command), flush=True)
    subprocess.run(command, check=True)


def main() -> None:
    """Compile each pure codec check and run its resulting host binary."""
    compiler = shutil.which("g++")
    if compiler is None:
        sys.exit("g++ is required for the pure protocol wire codec checks")
    BUILD.mkdir(parents=True, exist_ok=True)
    suffix = ".exe" if sys.platform == "win32" else ""
    for name, source, label in CHECKS:
        executable = BUILD / f"{name}{suffix}"
        run(
            [
                compiler,
                "-std=c++20",
                "-Wall",
                "-Wextra",
                "-Werror",
                f"-I{COMPONENTS}",
                str(ROOT / source),
                "-o",
                str(executable),
            ]
        )
        run([str(executable)])
        print(f"PASS: pure {label}", flush=True)


if __name__ == "__main__":
    main()
