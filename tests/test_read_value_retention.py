"""Compile/run only the small structured-value unit, not protocol/runtime suites."""

from __future__ import annotations

import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tests/.esphome/read-value-retention"
BUILD.mkdir(parents=True, exist_ok=True)
binary = BUILD / "read_value_retention"
subprocess.run(
    [
        "g++",
        "-std=c++17",
        "-Wall",
        "-Wextra",
        "-Werror",
        "-DZEHNDER_READ_VALUE_CAPACITY=4",
        "-DZEHNDER_READ_TEXT_CAPACITY=4",
        "-I",
        str(ROOT),
        str(ROOT / "tests/read_value_retention_checks.cpp"),
        "-o",
        str(binary),
    ],
    check=True,
)
subprocess.run([str(binary)], check=True)
