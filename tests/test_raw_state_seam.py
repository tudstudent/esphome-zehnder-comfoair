"""Compile and run the privileged raw-state test-fixture seam checks.

The default/non-opt-in build is verified by a negative compile that must fail
with the private ``RawStateStore::last_commit_id_`` access error. The opted-in
build defines ``ZEHNDER_RAW_STATE_TEST_ACCESS=1`` for the whole test target
before header inclusion, uses two translation units sharing the same guard,
exercises the real store at the terminal identity boundary, and compares store
layout/alignment in two separate consistent builds. The guard is never defined
by production/SDK configurations or by HOST selection alone.
"""

from __future__ import annotations

import shutil
import subprocess
import sys
from collections.abc import Sequence
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tests/.esphome/raw-state-seam"
COMPONENTS = ROOT / "components/zehnder_comfoair_q"
TESTS = ROOT / "tests"
GUARD = "-DZEHNDER_RAW_STATE_TEST_ACCESS=1"
GUARD_MACRO = "ZEHNDER_RAW_STATE_TEST_ACCESS"
COMMON = ["-std=c++20", "-Wall", "-Wextra", "-Werror", f"-I{COMPONENTS}", f"-I{TESTS}"]


def check_contract(condition: bool, contract: str) -> None:
    """Print and record one seam contract assertion, raising on failure."""
    if not condition:
        raise AssertionError(contract)
    print(f"PASS: {contract}", flush=True)


def run(command: Sequence[str]) -> None:
    """Print and execute one checked subprocess command."""
    print("+", " ".join(str(part) for part in command), flush=True)
    subprocess.run(command, check=True)


def check_guard_absent_from_non_seam_inputs() -> None:
    """Verify the opt-in guard is absent from production, SDK, build and HOST inputs."""
    production_inputs = [
        *ROOT.glob("*.yml"),
        *ROOT.glob("boards/*.yml"),
        *ROOT.glob("packages/*.yml"),
        *ROOT.glob("tests/firmware/*.yml"),
        *ROOT.glob("tests/dashboard*_config.yml"),
        ROOT / "Makefile",
        ROOT / "Makefile.common",
        ROOT / "requirements.txt",
    ]
    offenders = [str(path.relative_to(ROOT)) for path in production_inputs if GUARD_MACRO in path.read_text(encoding="utf-8")]
    check_contract(not offenders, f"guard macro absent from production/SDK config and build inputs (offenders={offenders})")
    host_scripts = [ROOT / "tests/test_startup.py", ROOT / "tests/test_entity_free.py"]
    host_offenders = [str(path.relative_to(ROOT)) for path in host_scripts if GUARD_MACRO in path.read_text(encoding="utf-8")]
    check_contract(
        not host_offenders, f"HOST/default tests do not opt in through HOST selection alone (offenders={host_offenders})"
    )


def check_default_access_rejected(compiler: str) -> None:
    """Compile the privileged probe without the guard and require private-access errors."""
    source = TESTS / "raw_state_seam_default_probe.cpp"
    executable = BUILD / "raw_state_seam_default_probe"
    command = [compiler, *COMMON, str(source), "-o", str(executable)]
    print("+", " ".join(command), flush=True)
    result = subprocess.run(command, check=False, capture_output=True, text=True)
    combined = result.stdout + result.stderr
    print(combined, end="", flush=True)
    check_contract(result.returncode != 0, "default non-opt-in build rejects the privileged fixture")
    error_lines = [line for line in combined.splitlines() if "error:" in line]
    check_contract(bool(error_lines), "default build reports a compiler error for the privileged fixture")
    check_contract(
        all(
            "is private within this context" in line and ("last_commit_id_" in line or "entries_" in line) for line in error_lines
        ),
        "every default-build compile error is a private RawStateStore member access rejection",
    )
    check_contract(
        any("last_commit_id_" in line for line in error_lines),
        "default build rejects privileged access to private last_commit_id_",
    )
    check_contract(not executable.exists(), "default-build negative probe produces no executable")


def check_opt_in_seam(compiler: str) -> None:
    """Compile both opted-in translation units with one guard and run the real-store checks."""
    main_object = BUILD / "raw_state_seam_checks.o"
    peer_object = BUILD / "raw_state_seam_peer.o"
    executable = BUILD / "raw_state_seam_checks"
    run([compiler, *COMMON, GUARD, "-c", str(TESTS / "raw_state_seam_checks.cpp"), "-o", str(main_object)])
    run([compiler, *COMMON, GUARD, "-c", str(TESTS / "raw_state_seam_peer.cpp"), "-o", str(peer_object)])
    run([compiler, str(main_object), str(peer_object), "-o", str(executable)])
    run([str(executable)])


def check_layout_unchanged(compiler: str) -> None:
    """Compare store layout/alignment in separate default and opted-in builds."""
    source = TESTS / "raw_state_layout_probe.cpp"
    default_executable = BUILD / "raw_state_layout_probe_default"
    opt_in_executable = BUILD / "raw_state_layout_probe_opt_in"
    run([compiler, *COMMON, str(source), "-o", str(default_executable)])
    run([compiler, *COMMON, GUARD, str(source), "-o", str(opt_in_executable)])
    default = subprocess.run([str(default_executable)], check=True, capture_output=True, text=True)
    opt_in = subprocess.run([str(opt_in_executable)], check=True, capture_output=True, text=True)
    print("default layout probe output:\n" + default.stdout, end="", flush=True)
    print("opt-in layout probe output:\n" + opt_in.stdout, end="", flush=True)
    check_contract(bool(default.stdout.strip()), "default layout probe reports store sizes and alignments")
    check_contract(
        default.stdout == opt_in.stdout,
        "opted-in guard adds no store layout, alignment or trait change in separate consistent builds",
    )
    for token in ("uint16_1_8", "uint16_2_8", "uint16_3_16", "custom_2_4"):
        check_contract(f"{token} size=" in default.stdout, f"layout probe reports {token}")


def main() -> None:
    """Run the negative default, opted-in real-store and layout comparison checks."""
    compiler = shutil.which("g++")
    if compiler is None:
        sys.exit("g++ is required for the raw-state privileged test fixture seam checks")
    BUILD.mkdir(parents=True, exist_ok=True)
    check_guard_absent_from_non_seam_inputs()
    check_default_access_rejected(compiler)
    check_opt_in_seam(compiler)
    check_layout_unchanged(compiler)
    print("PASS: raw-state privileged test fixture seam checks", flush=True)


if __name__ == "__main__":
    main()
