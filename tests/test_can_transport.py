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
from collections.abc import Sequence
from pathlib import Path
from typing import Any

import yaml

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tests/.esphome/can-transport"
STUBS = ROOT / "tests/stubs"

# Raw diagnostic receive bindings per production configuration. Preferred PDO
# receive lives on the component's selected-PDO root listener, so only the base
# diagnostic dump is a raw trigger; optional packages add pdo_selection/on_pdo.
EXPECTED_BINDINGS = {
    "tests/firmware/airflow_constraints.yml": [
        (0, 0, True, None),
    ],
    "tests/firmware/modulated_fan_speed.yml": [
        (0, 0, True, None),
    ],
}

TRIGGER_PATTERN = re.compile(
    r"new\(\s*(\w+)\s*\)\s*zehnder_comfoair_q::CanFrameTrigger\("
    r"\s*comfoair->get_transport\(\),\s*(\d+),\s*(\d+),\s*(true|false)\s*\);"
)
RTR_PATTERN = re.compile(r"(\w+)->set_remote_transmission_request\((true|false)\);")
AUTOMATION_PATTERN = re.compile(r"new\(\s*\w+\s*\)\s*Automation<std::vector<uint8_t>, uint32_t, bool>\(")
RESERVATION_PATTERN = re.compile(
    r"if\s*\(\s*!\s*(\w+)->configure_frame_listeners\(\s*(\d+)\s*\)\s*\)"
    r"\s*(\w+)->mark_failed\(\);"
)


def run(command: Sequence[str], *, cwd: Path | None = None) -> None:
    """Print and execute one checked transport/tooling command."""
    print("+", " ".join(str(part) for part in command), flush=True)
    subprocess.run(command, check=True, cwd=cwd)


def build_and_run_transport_checks() -> None:
    """Compile and execute the host transport checks."""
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


def check_package_configuration() -> None:
    """Check production and opt-in package receive/serving configuration."""
    package = yaml.safe_load((ROOT / "packages/canbus.yml").read_text())
    bus = package["canbus"]
    assert len(bus) == 1
    assert "on_frame" not in bus[0], "physical canbus must not keep a raw receive binding"
    component = package["zehnder_comfoair_q"]["on_frame"]
    assert len(component) == 1, "raw dump is the sole external CAN frame consumer"
    for default in ("base", "dashboard"):
        text = (ROOT / f"packages/{default}.yml").read_text()
        assert "airflow_constraints" not in text and "modulated_fan_speed" not in text, (
            f"packages/{default}.yml must keep both optional packages disabled by default"
        )
    for name in ("airflow_constraints", "modulated_fan_speed"):
        optional = yaml.safe_load((ROOT / f"packages/{name}.yml").read_text())
        assert "canbus" not in optional
        assert "on_frame" not in optional["zehnder_comfoair_q"]
        assert len(optional["zehnder_comfoair_q"]["on_pdo"]) == 1
        assert len(optional["zehnder_comfoair_q"]["pdo_selection"]) == 1


DASHBOARD_URL = "https://github.com/yoziru/esphome-zehnder-comfoair.git"
DASHBOARD_FILES = ["zehnder-comfoair-q-m5stack-nanoc6.dashboard.yml"]


class _FixtureLoader(yaml.SafeLoader):
    """Fixture loader: test fixtures contain !secret values without a secret store."""


def _ignore_unknown_tag(loader, tag_suffix, node):
    return None


_FixtureLoader.add_multi_constructor("!", _ignore_unknown_tag)


def load_fixture(name: str) -> Any:
    """Load one YAML dashboard fixture with Home Assistant tags ignored."""
    return yaml.load((ROOT / name).read_text(), Loader=_FixtureLoader)


def check_dashboard_fixtures() -> None:
    """Validate dashboard fixture pins and local component wiring."""
    # Production Device Builder plumbing: the package default ref is selected by
    # the device configuration, and the components use that same substitution.
    dashboard = load_fixture("packages/dashboard.yml")
    assert dashboard["substitutions"]["zehnder_comfoair_ref"] == "main"
    assert "external_components.dashboard.yml" in (ROOT / "packages/dashboard.yml").read_text()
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
        [sys.executable, "-m", "esphome", "compile", "--only-generate", str(config)],
        cwd=ROOT,
    )
    build = build_root if build_root is not None else ROOT / "tests/firmware/.esphome/build"
    sources = sorted(build.rglob("main.cpp"), key=lambda path: path.stat().st_mtime)
    if not sources:
        sys.exit(f"ESPHome did not generate a main.cpp for {config}")
    return sources[-1].read_text()


def check_component_pipeline_source() -> None:
    """Check the production source uses one selected receive/decode path."""
    component = ROOT / "components/zehnder_comfoair_q"
    header = (component / "zehnder_comfoair_q.h").read_text()
    cpp = (component / "zehnder_comfoair_q.cpp").read_text()
    pipeline = (component / "pdo_pipeline.h").read_text()

    # No old mixed receive/publish adapter or shadow receive/decode path remains.
    assert "publish_duration_state" not in header + cpp
    assert "publish_stored_duration_" not in header + cpp
    assert "raw_state_store_.commit(" not in cpp
    assert "decode_pdo_value(" not in cpp
    assert "decode_representation(" in pipeline and pipeline.count("decode_representation(") == 1, (
        "the pipeline must own the one shared representation decode"
    )
    assert "decode_representation(" not in cpp
    assert cpp.count("pdo_pipeline_.receive(") == 1
    assert "pdo_pipeline_.get_raw_state(" in header
    assert "receive_pdo(" in cpp
    assert "add_frame_listener(this)" not in cpp, "root setup registration is replaced by pre-connect configuration"


def check_generated_bindings() -> None:
    """Check generated selected receive and stored-only serving bindings."""
    config = ROOT / "tests/.esphome/startup/startup-no-climate.yaml"
    if not config.exists():
        import test_startup

        test_startup.run(False)
    # Host-only generation: no WiFi/Improv library-fetch path is involved.
    run([sys.executable, "-B", "-m", "esphome", "compile", "--only-generate", str(config)])
    source = (config.parent / "startup-no-climate/src/main.cpp").read_text()
    assert "canbus::CanbusTrigger" not in source
    assert "comfoair_on_frame_case" not in source
    source = re.sub(r"^\s*//.*$", "", source, flags=re.MULTILINE)
    assert "auto receive_result" not in source, "no external duplicate receive route"
    assert source.count("PdoCommitTrigger::callback") == 3
    serving = re.findall(r"serve_pdo_(\w+)\([^;]*\bselection,\s*received_ms,\s*commit_id\)", source)
    assert serving.count("sensor") == 37
    assert serving.count("text") == 6
    assert serving.count("duration") == 2
    assert serving.count("bitmask_text") == 1
    for args in re.findall(r"serve_pdo_\w+\(([^;]*)\);", source):
        assert not re.search(r"\b(x|can_id|remote_transmission_request)\b", args)
    assert "Representation::UINT64" in source
    assert len(TRIGGER_PATTERN.findall(source)) == 1
    assert "configure_frame_listeners(2)" in source, (
        "merged all46/three-callback host must reserve the internal root plus its one raw diagnostic"
    )
    assert re.search(
        r"if \(!comfoair->set_pdo_selection\(.*?\)\) \{\s*"
        r'ESP_LOGE\("comfoairq", "PDO selection configuration failed"\);\s*'
        r"comfoair->mark_failed\(\);\s*\}",
        source,
        flags=re.DOTALL,
    ), "generated selection refusal must mark the component failed"
    assert re.search(
        r"if \(!comfoair->add_pdo_commit_callback\(.*?\)\) \{\s*"
        r'ESP_LOGE\("comfoairq", "PDO commit callback registration failed"\);\s*'
        r"comfoair->mark_failed\(\);\s*\}",
        source,
        flags=re.DOTALL,
    ), "generated commit-callback refusal must mark the component failed"
    print("PASS: actual all46 generated stored-only serving bindings")


def check_generated_raw_bindings(config, expected):
    source = generated_main_cpp(config)
    reservations = [(match.group(1), int(match.group(2)), match.group(3)) for match in RESERVATION_PATTERN.finditer(source)]
    assert reservations == [("comfoair", len(expected) + 1, "comfoair")], (
        f"{config}: expected one exact reservation for the internal PDO root plus {len(expected)} "
        f"raw triggers, got {reservations}"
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

    # The actual production diagnostic lambda must be attached to the new
    # trigger, not to a canbus trigger or a test-only copy.
    assert "canbus::CanbusTrigger" not in source, f"{config}: raw consumers still use canbus.on_frame"
    assert len(AUTOMATION_PATTERN.findall(source)) == len(expected)
    assert "PdoCommitTrigger::callback" in source
    if "airflow_constraints" in config:
        assert re.search(r"\.endpoint_id\s*=\s*230", source)
        assert re.search(r"\.representation\s*=\s*zehnder_comfoair_q::Representation::UINT64", source)
        assert "serve_pdo_bitmask_text(comfoair, airflow_constraints" in source
    else:
        assert re.search(r"\.endpoint_id\s*=\s*226", source)
        assert re.search(r"\.representation\s*=\s*zehnder_comfoair_q::Representation::UINT16", source)
        assert "serve_pdo_sensor(comfoair, modulated_fan_speed" in source


def check_zero_listener_configuration() -> None:
    """Generate and check a zero raw-trigger configuration's emitted root budget."""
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
    reservations = [(match.group(1), int(match.group(2)), match.group(3)) for match in RESERVATION_PATTERN.finditer(source)]
    assert reservations == [("comfoair", 1, "comfoair")], (
        f"zero raw on_frame config must reserve exactly its internal PDO root listener, got {reservations}"
    )
    assert not TRIGGER_PATTERN.search(source), "zero raw consumer config must not generate a raw trigger"
    assert "CanFrameTrigger" not in source, "zero raw consumer config must not reference a raw trigger"
    assert "canbus::CanbusTrigger" not in source, "zero raw consumer config must not use canbus.on_frame"
    assert "set_pdo_selection" not in source, "zero selected PDOs emit no selection plan"


def check_multiple_raw_listener_configuration() -> None:
    """Generate and check a configuration with two raw diagnostics plus the root."""
    BUILD.mkdir(parents=True, exist_ok=True)
    config_path = BUILD / "multiple_raw.yml"
    build_root = BUILD / "multiple-raw-build"
    config = {
        "esphome": {"name": "multiple-raw", "build_path": str(build_root)},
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
            "on_frame": [
                {"can_id": 0, "can_id_mask": 0, "use_extended_id": True, "then": [{"lambda": "return;"}]},
                {
                    "can_id": 0x1FFFFFFF,
                    "can_id_mask": 0x1FFFFFFF,
                    "use_extended_id": True,
                    "then": [{"lambda": "return;"}],
                },
            ],
        },
    }
    config_path.write_text(yaml.safe_dump(config, sort_keys=False))
    source = generated_main_cpp(str(config_path), build_root)
    reservations = [(match.group(1), int(match.group(2)), match.group(3)) for match in RESERVATION_PATTERN.finditer(source)]
    assert reservations == [("comfoair", 3, "comfoair")], (
        f"multiple raw consumers must reserve one PDO root plus two raw triggers, got {reservations}"
    )
    assert len(TRIGGER_PATTERN.findall(source)) == 2
    assert "CanFrameTrigger" in source and "configure_frame_listeners(3)" in source


def main() -> None:
    """Run transport, package, dashboard and generated-binding checks."""
    check_package_configuration()
    check_component_pipeline_source()
    check_dashboard_fixtures()
    build_and_run_transport_checks()
    check_generated_bindings()
    for config, expected in EXPECTED_BINDINGS.items():
        check_generated_raw_bindings(config, expected)
    check_zero_listener_configuration()
    check_multiple_raw_listener_configuration()
    print("PASS: CAN transport host checks and generated receive bindings", flush=True)


if __name__ == "__main__":
    main()
