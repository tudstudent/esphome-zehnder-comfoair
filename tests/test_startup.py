"""Compile and run actual ESPHome C++/YAML on the host, without an ESP32."""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tests/.esphome/startup"


def apply_test_variant(config: dict) -> None:
    """Apply the selected sanitizer or iterator-bounds host build variant."""
    if os.environ.get("ESPHOME_TEST_SANITIZE") == "1":
        config["esphome"]["platformio_options"] = {"build_flags": ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]}
    if os.environ.get("ESPHOME_TEST_BOUNDS") == "1":
        flags = (
            ["-D_LIBCPP_ABI_BOUNDED_ITERATORS_IN_VECTOR=1", "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG"]
            if sys.platform == "darwin"
            else ["-D_GLIBCXX_DEBUG"]
        )
        config["esphome"].setdefault("platformio_options", {}).setdefault("build_flags", []).extend(flags)


def run(climate: bool) -> None:
    """Build and execute the normal or climate host firmware and checks."""
    name = "startup-climate" if climate else "startup-no-climate"
    packages = ["pdo_selection", "pdo_serving", "binary_sensors", "sensors", "text_sensors", "select", "switch", "fan"]
    if climate:
        packages.append("climate")
    packages.append("modulated_fan_speed")
    packages.append("airflow_constraints")
    packages.append("filter_lifetime")
    packages.append("temperature_profile_mode")
    canbus_package = yaml.safe_load((ROOT / "packages/canbus.yml").read_text())
    bus = canbus_package["canbus"][0]
    bus.update(platform="test_canbus", id="test_bus")
    del bus["tx_pin"], bus["rx_pin"]
    # The production raw receive automations live on the component, not on canbus,
    # so the tested component config has to carry them as well.
    component = canbus_package["zehnder_comfoair_q"]
    component["id"] = "comfoair"
    component["canbus_id"] = "test_bus"
    component["request_ids"] = [65, 67]
    component["request_interval"] = "never"
    actions = [
        {"lambda": (ROOT / "tests/startup_checks.cpp").read_text()},
        {"delay": "1500ms"},
        {
            "lambda": """
            esphome::test_canbus::check(id(test_bus).sent.empty(),
                "feedback must not leave delayed outbound commands");
        """
        },
    ]
    for mode, offset in [(1, 2), (6, 1)]:
        actions.extend(
            [
                {
                    "lambda": f"""
                id(test_bus).receive(49, {mode});
                id(test_bus).sent.clear();
                id(auto_ventilation).turn_on();
            """
                },
                {"delay": "2500ms"},
                {
                    "lambda": f"""
                const auto &sent = id(test_bus).sent;
                esphome::test_canbus::check(sent.size() >= {offset + 2} &&
                    sent[{offset}].can_data_length_code == 4 && sent[{offset}].data[0] == 0x85 &&
                    sent[{offset}].data[2] == 0x08 && sent[{offset}].data[3] == 0x01 &&
                    sent[{offset + 1}].can_data_length_code == 4 && sent[{offset + 1}].data[0] == 0x85 &&
                    sent[{offset + 1}].data[2] == 0x01 && sent[{offset + 1}].data[3] == 0x01,
                    "Auto after delayed mode {mode} cancels both timers in order");
                id(test_bus).receive(49, 255);
                id(test_bus).sent.clear();
            """
                },
            ]
        )
    if climate:
        # These two frames per case are the existing configured climate
        # thermostat's P6/application profile action consuming PDO 274 source
        # access (and mode changes). They are NOT emitted by P4 passive PDO
        # serving: the per-row serving phases below run with the thermostat OFF
        # and the no-climate build never emits them.
        # Let the real thermostat's minimum run/off timers expire between actions.
        cases = [
            (0, "0xc8, 0x00", "HEAT", 2, "heating selects Warm"),  # 20.0 C
            (2, "0xe1, 0x00", None, 0, "idle selects Normal"),  # 22.5 C
            (0, "0x04, 0x01", "COOL", 1, "cooling selects Cool"),  # 26.0 C
        ]
        for profile, temperature, mode, expected, contract in cases:
            mode_call = (
                ""
                if mode is None
                else f"""
                auto call = id(comfoair_climate).make_call();
                call.set_mode(climate::CLIMATE_MODE_{mode});
                call.perform();
            """
            )
            actions.extend(
                [
                    {
                        "lambda": f"""
                    id(test_bus).receive(67, {profile});
                    id(test_bus).sent.clear();
                    id(test_bus).receive(274, std::vector<uint8_t>{{{temperature}}});
                    {mode_call}
                """
                    },
                    {"delay": "1500ms"},
                    {
                        "lambda": f"""
                    const auto &sent = id(test_bus).sent;
                    esphome::test_canbus::check(sent.size() == 2 &&
                        sent[0].data[1] == 0x84 && sent[0].data[2] == 0x15 &&
                        sent[0].data[3] == 0x03 && sent[0].data[4] == 0x01 && sent[1].data[6] == {expected},
                        "thermostat after synchronization: {contract}");
                """
                    },
                ]
            )
    actions.extend(
        [
            {
                "lambda": """
            auto &bus = *id(test_bus);
            bus.requests.clear();
            id(comfoair).set_request_ids({65, 67});
            id(comfoair).update();
            id(comfoair).update();
            esphome::test_canbus::check(bus.requests.size() == 1,
                "an update must not interleave a second request cycle");
        """
            },
            {"delay": "300ms"},
            {
                "lambda": """
            auto &requests = id(test_bus).requests;
            esphome::test_canbus::check(requests.size() == 2 &&
                requests[0].can_id == ((65u << 14) | 0x6a) &&
                requests[1].can_id == ((67u << 14) | 0x6a) &&
                requests[0].use_extended_id && requests[1].use_extended_id &&
                requests[0].remote_transmission_request && requests[1].remote_transmission_request,
                "delayed PDO cycle preserves order and sends extended RTR frames");
            id(comfoair).set_request_ids({});
            id(comfoair).update();
            esphome::test_canbus::check(requests.size() == 2, "empty request list sends nothing");
            id(comfoair).set_request_ids({65, 67});
            id(comfoair).update();
        """
            },
            {"delay": "300ms"},
            {
                "lambda": """
            const auto &requests = id(test_bus).requests;
            esphome::test_canbus::check(requests.size() == 4 &&
                requests[2].can_id == requests[0].can_id && requests[3].can_id == requests[1].can_id,
                "completed request cycle can start again");
        """
            },
        ]
    )
    if climate:
        actions.append(
            {
                "lambda": """
                auto off_call = id(comfoair_climate).make_call();
                off_call.set_mode(climate::CLIMATE_MODE_OFF);
                off_call.perform();
                id(test_bus).sent.clear();
                id(test_bus).requests.clear();
            """
            }
        )
    # Per-row existing-46 serving proof: actual production listener -> selection
    # -> shared decode/store -> on_pdo -> serving helper -> configured entity.
    # The phases let the configured filters run between typical and boundary
    # inputs, then prove malformed retention/result gating and the receive-value sweep.
    actions.extend(
        [
            {"lambda": (ROOT / "tests/startup_serving_pre.cpp").read_text()},
            {"delay": "1500ms"},
            {"lambda": (ROOT / "tests/startup_serving_mid.cpp").read_text()},
            {"delay": "1500ms"},
            {"lambda": (ROOT / "tests/startup_serving_post.cpp").read_text()},
        ]
    )
    actions.append(
        {
            "lambda": """
            esphome::test_canbus::check(global_preferences->sync(),
                "host preferences can be saved for a restart");
            std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
        """
        }
    )
    config = {
        "substitutions": {"filter_time": "1s", "filter_send_every": "1", "filter_window_size": "1"},
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "includes": [str(ROOT / "tests/startup_serving_checks.h")],
            "on_boot": [{"priority": -100, "then": actions}],
        },
        "host": {},
        "logger": {"level": "DEBUG"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [bus],
        "zehnder_comfoair_q": component,
    }
    apply_test_variant(config)
    BUILD.mkdir(parents=True, exist_ok=True)
    path = BUILD / f"{name}.yaml"
    includes = "packages:\n" + "".join(f"  {p}: !include {ROOT / 'packages' / (p + '.yml')}\n" for p in packages)
    # Verify actual ESPHome merge semantics, not a copied expected source list.
    from esphome.config import read_config
    from esphome.core import CORE

    CORE.reset()
    CORE.config_path = path
    path.write_text(yaml.safe_dump(config, sort_keys=False) + includes)
    merged = read_config({})
    assert merged is not None
    assert sorted(int(pdo) for pdo in merged["zehnder_comfoair_q"]["request_ids"]) == [65, 67, 226, 230]
    assert len(merged["canbus"]) == 1
    # Production receive uses the component transport listener; the remaining
    # on_frame entry is the diagnostic dump. Selection and serving cover all46
    # existing default plus opt-in bindings.
    assert len(merged["canbus"][0].get("on_frame", [])) == 0
    assert len(merged["zehnder_comfoair_q"]["on_frame"]) == 1
    assert len(merged["zehnder_comfoair_q"]["on_pdo"]) == 3
    assert len(merged["zehnder_comfoair_q"]["pdo_selection"]) == 46
    subprocess.run([sys.executable, "-m", "esphome", "compile", str(path)], check=True)
    generated = (BUILD / name / "src" / "main.cpp").read_text()
    assert "if (!comfoair->configure_frame_listeners(2)) comfoair->mark_failed();" in generated, (
        "merged host config must reserve the internal PDO root listener plus the one diagnostic raw trigger"
    )
    # Fresh preferences per run; do not inherit the workstation's host state.
    with tempfile.TemporaryDirectory(dir=BUILD) as prefs:
        for boot in ("fresh boot", "restart with saved preferences"):
            print(f"\n{name}: {boot}", flush=True)
            subprocess.run(
                [str(BUILD / name / ".pioenvs" / name / "program")],
                env={**os.environ, "ESPHOME_PREFDIR": prefs},
                check=True,
                # The production startup/feedback checks plus the two filtered
                # existing-46 serving phases run real-time delays on the host.
                timeout=30,
            )


def run_zero_listeners() -> None:
    """Host runtime and restart checks for a real configuration with zero on_frame."""
    name = "startup-zero-listeners"
    actions = [
        {"lambda": (ROOT / "tests/startup_zero_checks.cpp").read_text()},
        {"delay": "1500ms"},
        {
            "lambda": """
            esphome::test_canbus::check(id(test_bus).sent.empty(),
                "zero raw listener startup leaves no delayed outbound commands");
            esphome::test_canbus::check(global_preferences->sync(),
                "host preferences can be saved for a zero raw listener restart");
            if (!id(comfoair).configure_frame_listeners(1))
              id(comfoair).mark_failed();
            esphome::test_canbus::check(id(comfoair).is_failed(),
                "failed root listener configuration marks the component failed");
            std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
        """
        },
    ]
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "on_boot": [{"priority": -100, "then": actions}],
        },
        "host": {},
        "logger": {"level": "DEBUG"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [
            {
                "platform": "test_canbus",
                "id": "test_bus",
                "bit_rate": "50kbps",
                "can_id": 0,
            }
        ],
        "binary_sensor": [{"platform": "template", "id": "unused_binary_sensor"}],
        "sensor": [{"platform": "template", "id": "unused_sensor", "update_interval": "never"}],
        "text_sensor": [{"platform": "template", "id": "unused_text_sensor", "update_interval": "never"}],
        "zehnder_comfoair_q": {
            "id": "comfoair",
            "canbus_id": "test_bus",
            "request_ids": [],
            "request_interval": "never",
        },
    }
    apply_test_variant(config)
    BUILD.mkdir(parents=True, exist_ok=True)
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    subprocess.run([sys.executable, "-m", "esphome", "compile", str(path)], check=True)
    generated = (BUILD / name / "src" / "main.cpp").read_text()
    assert "if (!comfoair->configure_frame_listeners(1)) comfoair->mark_failed();" in generated, (
        "zero raw on_frame host config must reserve the internal PDO root listener and check failure"
    )
    assert "zehnder_comfoair_q::CanFrameTrigger(" not in generated, (
        "zero raw host config must not generate a raw trigger construction"
    )
    with tempfile.TemporaryDirectory(dir=BUILD) as prefs:
        for boot in ("fresh boot", "restart with saved preferences"):
            print(f"\n{name}: {boot}", flush=True)
            subprocess.run(
                [str(BUILD / name / ".pioenvs" / name / "program")],
                env={**os.environ, "ESPHOME_PREFDIR": prefs},
                check=True,
                timeout=15,
            )


if __name__ == "__main__":
    run(False)
    if "--no-climate" not in sys.argv:
        run(True)
    run_zero_listeners()
