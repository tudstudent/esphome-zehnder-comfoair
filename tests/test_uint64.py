"""Compile and execute exact UINT64 codec/store/format checks."""
from pathlib import Path
import subprocess
ROOT = Path(__file__).resolve().parents[1]
build = ROOT / "tests/.esphome/uint64"
build.mkdir(parents=True, exist_ok=True)
binary = build / "checks"
subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
    "-I" + str(ROOT / "components/zehnder_comfoair_q"), str(ROOT / "tests/uint64_checks.cpp"), "-o", str(binary)], check=True)
subprocess.run([str(binary)], check=True)
