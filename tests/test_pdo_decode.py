"""Compile and run the pure PDO wire decoder with a host compiler.

This test intentionally does not import or build ESPHome: the decoder header must
stay a standalone, exact wire contract. See tests/test_startup.py for the full
ESPHome host runtime that exercises the existing duration binding.
"""

import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tests/.esphome/pdo-decode"
COMPONENTS = ROOT / "components/zehnder_comfoair_q"


def run(command):
    print("+", " ".join(str(part) for part in command), flush=True)
    subprocess.run(command, check=True)


def main():
    compiler = shutil.which("g++")
    if compiler is None:
        sys.exit("g++ is required for the pure PDO decoder checks")
    BUILD.mkdir(parents=True, exist_ok=True)
    executable = BUILD / ("pdo_decode_checks.exe" if sys.platform == "win32" else "pdo_decode_checks")
    run(
        [
            compiler,
            "-std=c++20",
            "-Wall",
            "-Wextra",
            "-Werror",
            f"-I{COMPONENTS}",
            str(ROOT / "tests/pdo_decode_checks.cpp"),
            "-o",
            str(executable),
        ]
    )
    run([str(executable)])
    print("PASS: pure PDO wire decoder checks", flush=True)


if __name__ == "__main__":
    main()
