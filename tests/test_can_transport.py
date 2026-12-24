"""Host transport checks plus generated-code migration checks.

Full ESPHome host runtime tests require a POSIX host and stay in
tests/test_startup.py. This test compiles the real CanTransport helper against
a narrow host-only fake of the public ESPHome canbus API and verifies the C++
that ESPHome actually generates from the production YAML packages.
"""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tests/.esphome/can-transport"
STUBS = ROOT / "tests/stubs"

# Generated receive bindings per production configuration: the unmasked dump,
# the PDO 0x40 decoder and the optional diagnostic of that package.
EXPECTED_BINDINGS = {
    "tests/firmware/airflow_constraints.yml": [
        (0, 0, True, None),
        (0b00000000000000000000001000000, 0b11111000000000011111111000000, True, False),
        (0x398040, 0x1FFFFFC0, True, False),
    ],
    "tests/firmware/modulated_fan_speed.yml": [
        (0, 0, True, None),
        (0b00000000000000000000001000000, 0b11111000000000011111111000000, True, False),
        (0x388040, 0x1FFFFFC0, True, False),
    ],
}

TRIGGER_PATTERN = re.compile(
    r"new\(\s*(\w+)\s*\)\s*zehnder_comfoair_q::CanFrameTrigger\("
    r"\s*comfoair->get_transport\(\),\s*(\d+),\s*(\d+),\s*(true|false)\s*\);"
)
RTR_PATTERN = re.compile(
    r"(\w+)->set_remote_transmission_request\((true|false)\);"
)
AUTOMATION_PATTERN = re.compile(
    r"new\(\s*\w+\s*\)\s*Automation<std::vector<uint8_t>, uint32_t, bool>\("
)
RESERVATION_PATTERN = re.compile(
    r"if\s*\(\s*!\s*(\w+)->configure_frame_listeners\(\s*(\d+)\s*\)\s*\)"
    r"\s*(\w+)->mark_failed\(\);"
)


def run(command, **kwargs):
    print("+", " ".join(str(part) for part in command), flush=True)
    subprocess.run(command, check=True, **kwargs)


def build_and_run_transport_checks():
    compiler = shutil.which("g++")
    if compiler is None:
        sys.exit("g++ is required for the host transport checks")
    BUILD.mkdir(parents=True, exist_ok=True)
    executable = BUILD / ("can_transport_checks.exe" if sys.platform == "win32" else "can_transport_checks")
    run(
        [
            compiler,
            "-std=c++20",
            "-Wall",
            "-Wextra",
            "-Werror",
            f"-I{STUBS}",
            f"-I{ROOT / 'components/zehnder_comfoair_q'}",
            str(ROOT / "tests/can_transport_checks.cpp"),
            str(ROOT / "components/zehnder_comfoair_q/can_transport.cpp"),
            "-o",
            str(executable),
        ]
    )
    run([str(executable)])


def check_package_configuration():
    package = yaml.safe_load((ROOT / "packages/canbus.yml").read_text())
    bus = package["canbus"]
    assert len(bus) == 1
    assert "on_frame" not in bus[0], "physical canbus must not keep a raw receive binding"
    component = package["zehnder_comfoair_q"]["on_frame"]
    assert len(component) == 2, "component transport must carry both raw receive bindings"

    for name in ("airflow_constraints", "modulated_fan_speed"):
        optional = yaml.safe_load((ROOT / f"packages/{name}.yml").read_text())
        assert "canbus" not in optional, f"{name} must not extend the physical canbus"
        assert len(optional["zehnder_comfoair_q"]["on_frame"]) == 1
        binding = optional["zehnder_comfoair_q"]["on_frame"][0]
        assert binding["use_extended_id"] is True
        assert binding["remote_transmission_request"] is False


DASHBOARD_URL = "https://github.com/yoziru/esphome-zehnder-comfoair.git"
DASHBOARD_FILES = ["zehnder-comfoair-q-m5stack-nanoc6.dashboard.yml"]


class _FixtureLoader(yaml.SafeLoader):
    """Fixture loader: test fixtures contain !secret values without a secret store."""


def _ignore_unknown_tag(loader, tag_suffix, node):
    return None


_FixtureLoader.add_multi_constructor("!", _ignore_unknown_tag)


def load_fixture(name):
    return yaml.load((ROOT / name).read_text(), Loader=_FixtureLoader)


def check_dashboard_fixtures():
    # Production Device Builder plumbing: the package default ref is selected by
    # the device configuration, and the components use that same substitution.
    dashboard = load_fixture("packages/dashboard.yml")
    assert dashboard["substitutions"]["zehnder_comfoair_ref"] == "main"
    assert "external_components.dashboard.yml" in (
        ROOT / "packages/dashboard.yml"
    ).read_text()
    external = load_fixture("packages/external_components.dashboard.yml")
    assert len(external) == 1
    source = external[0]["source"]
    assert external[0]["components"] == ["zehnder_comfoair_q"]
    assert source == {
        "type": "git",
        "url": DASHBOARD_URL,
        "ref": "${zehnder_comfoair_ref}",
        "path": "components",
    }

    # Immutable matching-ref adoption: one substitution feeds both the remote
    # package import and its component source.
    adopted = load_fixture("tests/dashboard_config.yml")
    pinned = adopted["substitutions"]["zehnder_comfoair_ref"]
    assert re.fullmatch(r"[0-9a-f]{40}", pinned), "adoption must pin an immutable commit"
    package = adopted["packages"]["yoziru.esphome-zehnder-comfoair"]
    assert package == {
        "url": DASHBOARD_URL,
        "ref": "${zehnder_comfoair_ref}",
        "files": DASHBOARD_FILES,
    }

    # Current-checkout fixture: local dashboard packages plus an explicit local
    # component source declared last so it takes precedence over the package's
    # pinned remote source. ESPHome config validation proves the selection.
    current = load_fixture("tests/dashboard_current_config.yml")
    assert current["substitutions"]["zehnder_comfoair_ref"] == pinned
    assert list(current["packages"])[-1] == "local_components"
    local = current["packages"]["local_components"]["external_components"]
    assert local == [
        {
            "source": {"type": "local", "path": "../components"},
            "components": ["zehnder_comfoair_q"],
        }
    ]


def generated_main_cpp(config: str, build_root: Path | None = None) -> str:
    """Generate one ESPHome config and return its newest generated main.cpp text."""
    if not (ROOT / "tests/firmware/secrets.yaml").exists():
        sys.exit(
            "tests/firmware/secrets.yaml is missing; copy secrets.yaml.example there "
            "for code generation (CI does this before running the tests)"
        )
    run(
        [sys.executable, "-m", "esphome", "compile", "--only-generate", config],
        cwd=ROOT,
    )
    build = build_root if build_root is not None else ROOT / "tests/firmware/.esphome/build"
    sources = sorted(build.rglob("main.cpp"), key=lambda path: path.stat().st_mtime)
    if not sources:
        sys.exit(f"ESPHome did not generate a main.cpp for {config}")
    return sources[-1].read_text()


def check_generated_bindings(config, expected):
    source = generated_main_cpp(config)
    reservations = [
        (match.group(1), int(match.group(2)), match.group(3))
        for match in RESERVATION_PATTERN.finditer(source)
    ]
    assert reservations == [("comfoair", len(expected), "comfoair")], (
        f"{config}: expected one exact raw listener reservation for {len(expected)} triggers, "
        f"got {reservations}"
    )

    bindings = {}
    for match in TRIGGER_PATTERN.finditer(source):
        bindings[match.group(1)] = [
            int(match.group(2)),
            int(match.group(3)),
            match.group(4) == "true",
            None,
        ]
    for match in RTR_PATTERN.finditer(source):
        if match.group(1) in bindings:
            bindings[match.group(1)][3] = match.group(2) == "true"

    assert len(bindings) == len(expected), f"{config}: expected {len(expected)} raw receive bindings"
    assert [tuple(binding) for binding in bindings.values()] == expected, f"{config}: generated filters differ"

    # The actual production lambdas must be attached to the new trigger, not to
    # a canbus trigger or a test-only copy.
    assert "canbus::CanbusTrigger" not in source, f"{config}: raw consumers still use canbus.on_frame"
    assert len(AUTOMATION_PATTERN.findall(source)) == len(expected)
    assert "comfoair_on_frame_case( 65, comfoair, fan_level_raw" in source
    duration_call = re.compile(
        r"publish_duration_state\(\s*next_fan_change_in_raw\s*,\s*"
        r"next_fan_change_in\s*,\s*x\s*,\s*81\s*,\s*can_id\s*,\s*true\s*,\s*"
        r"remote_transmission_request\s*\)"
    )
    assert duration_call.search(source), f"{config}: duration 81 must store then serve the raw sample"
    assert re.search(
        r"publish_duration_state\(\s*next_bypass_change_in_raw\s*,\s*next_bypass_change_in\s*,"
        r"\s*x\s*,\s*82\s*,",
        source,
    ), f"{config}: duration 82 must use the component-owned store path"
    if "airflow_constraints" in config:
        assert "airflow_constraints_to_string(x)" in source
    else:
        assert "publish_state(modulated_fan_speed, x, true)" in source


def check_zero_listener_configuration() -> None:
    """Generate and check a zero raw-listener configuration's emitted budget and triggers."""
    BUILD.mkdir(parents=True, exist_ok=True)
    config_path = BUILD / "zero_listener.yml"
    build_root = BUILD / "zero-listener-build"
    config = {
        "esphome": {"name": "zero-listener", "build_path": str(build_root)},
        "esp32": {"board": "esp32-s3-devkitc-1", "variant": "esp32s3"},
        "logger": {},
        "external_components": [
            {
                "source": {"type": "local", "path": str(ROOT / "components")},
                "components": ["zehnder_comfoair_q"],
            }
        ],
        "canbus": [
            {
                "platform": "esp32_can",
                "id": "comfoair_canbus",
                "tx_pin": "GPIO2",
                "rx_pin": "GPIO1",
                "bit_rate": "50kbps",
                "can_id": 0,
            }
        ],
        "zehnder_comfoair_q": {
            "id": "comfoair",
            "canbus_id": "comfoair_canbus",
            "request_ids": [],
            "request_interval": "never",
        },
    }
    config_path.write_text(yaml.safe_dump(config, sort_keys=False))
    source = generated_main_cpp(str(config_path), build_root)
    reservations = [
        (match.group(1), int(match.group(2)), match.group(3))
        for match in RESERVATION_PATTERN.finditer(source)
    ]
    assert reservations == [("comfoair", 0, "comfoair")], (
        f"zero raw consumer config must reserve exactly zero listeners, got {reservations}"
    )
    assert not TRIGGER_PATTERN.search(source), "zero raw consumer config must not generate a raw trigger"
    assert "CanFrameTrigger" not in source, "zero raw consumer config must not reference a raw trigger"
    assert "canbus::CanbusTrigger" not in source, "zero raw consumer config must not use canbus.on_frame"


def main():
    check_package_configuration()
    check_dashboard_fixtures()
    build_and_run_transport_checks()
    for config, expected in EXPECTED_BINDINGS.items():
        check_generated_bindings(config, expected)
    check_zero_listener_configuration()
    print("PASS: CAN transport host checks and generated receive bindings", flush=True)


if __name__ == "__main__":
    main()
