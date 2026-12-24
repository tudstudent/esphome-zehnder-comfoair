"""Host transport checks plus generated-code migration checks.

Full ESPHome host runtime tests require a POSIX host and stay in
tests/test_startup.py. This test compiles the real CanTransport helper against
a narrow host-only fake of the public ESPHome canbus API and verifies the C++
that ESPHome actually generates from the production YAML packages.
"""

import re
import shutil
import subprocess
import sys
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tests/.esphome/can-transport"
STUBS = ROOT / "tests/stubs"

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
    assert len(component) == 1, "raw dump is the sole external CAN frame consumer"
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


def generated_main_cpp(config):
    if not (ROOT / "tests/firmware/secrets.yaml").exists():
        sys.exit(
            "tests/firmware/secrets.yaml is missing; copy secrets.yaml.example there "
            "for code generation (CI does this before running the tests)"
        )
    run(
        [sys.executable, "-m", "esphome", "compile", "--only-generate", config],
        cwd=ROOT,
    )
    build = ROOT / "tests/firmware/.esphome/build"
    sources = sorted(build.rglob("main.cpp"), key=lambda path: path.stat().st_mtime)
    if not sources:
        sys.exit(f"ESPHome did not generate a main.cpp for {config}")
    return sources[-1].read_text()


def check_component_pipeline_source():
    component = ROOT / "components/zehnder_comfoair_q"
    header = (component / "zehnder_comfoair_q.h").read_text()
    cpp = (component / "zehnder_comfoair_q.cpp").read_text()
    pipeline = (component / "pdo_pipeline.h").read_text()

    # No old mixed receive/publish adapter or shadow receive/decode path remains.
    assert "publish_duration_state" not in header + cpp
    assert "publish_stored_duration_" not in header + cpp
    assert "raw_state_store_.commit(" not in cpp
    assert "decode_pdo_value(" not in cpp
    assert pipeline.count("decode_pdo_value(") == 1, "the pipeline must own the one shared decode"
    assert cpp.count("pdo_pipeline_.receive(") == 1
    assert "pdo_pipeline_.get_raw_state(" in header
    assert "receive_pdo(" in cpp


def check_generated_bindings():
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
    assert "PdoType::UINT64" in source
    assert len(TRIGGER_PATTERN.findall(source)) == 1
    print("PASS: actual all46 generated stored-only serving bindings")


def main():
    check_package_configuration()
    check_component_pipeline_source()
    check_dashboard_fixtures()
    build_and_run_transport_checks()
    check_generated_bindings()
    print("PASS: CAN transport host checks and generated receive bindings", flush=True)


if __name__ == "__main__":
    main()
