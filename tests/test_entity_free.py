"""Compile and run a real host configuration without any serving entities.

The generated ESPHome configuration defines the CAN transport and the component
with only a raw on_frame automation that calls ``receive_duration_state``. No
sensor, binary_sensor or text_sensor component is configured, so the test
proves the P3 RX/decode/store/read path compiles and executes independently of
entity publication and processing. See tests/test_startup.py for the normal
serving-enabled production route.
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile
from collections.abc import Mapping, Sequence
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "tests/.esphome/entity-free"
NAME = "p3-entity-free"


def run(command: Sequence[str], env: Mapping[str, str] | None = None) -> None:
    """Print and execute one checked subprocess command."""
    print("+", " ".join(str(part) for part in command), flush=True)
    subprocess.run(command, check=True, env=env)


def main() -> None:
    """Build the entity-free host firmware and run its raw RX/read assertions."""
    build = BUILD / NAME
    config = {
        "esphome": {
            "name": NAME,
            "build_path": str(build),
            "on_boot": [
                {
                    "priority": -100,
                    "then": [{"lambda": (ROOT / "tests/entity_free_checks.cpp").read_text()}],
                }
            ],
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
                "can_id": 0,
                "bit_rate": "50kbps",
            }
        ],
        "zehnder_comfoair_q": {
            "id": "comfoair",
            "canbus_id": "test_bus",
            "request_interval": "never",
            "request_ids": [],
            "on_frame": [
                {
                    "can_id": 0b00000000000000000000001000000,
                    "can_id_mask": 0b11111000000000011111111000000,
                    "use_extended_id": True,
                    "remote_transmission_request": False,
                    "then": [
                        {
                            "lambda": """auto pdo_id = id(comfoair)->get_pdo_id_from_can_id(can_id);
switch (pdo_id) {
  case 81:
    id(comfoair)->receive_duration_state(x, 81, can_id, true, remote_transmission_request);
    break;
  case 82:
    id(comfoair)->receive_duration_state(x, 82, can_id, true, remote_transmission_request);
    break;
}"""
                        }
                    ],
                }
            ],
        },
    }
    if os.environ.get("ESPHOME_TEST_SANITIZE") == "1":
        config["esphome"]["platformio_options"] = {"build_flags": ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]}
    if os.environ.get("ESPHOME_TEST_BOUNDS") == "1":
        flags = (
            [
                "-D_LIBCPP_ABI_BOUNDED_ITERATORS_IN_VECTOR=1",
                "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG",
            ]
            if sys.platform == "darwin"
            else ["-D_GLIBCXX_DEBUG"]
        )
        config["esphome"].setdefault("platformio_options", {}).setdefault("build_flags", []).extend(flags)
    BUILD.mkdir(parents=True, exist_ok=True)
    path = BUILD / f"{NAME}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run([sys.executable, "-m", "esphome", "compile", str(path)])
    defined = {
        line.split()[1]
        for line in (build / "src/esphome/core/defines.h").read_text().splitlines()
        if line.startswith("#define ") and len(line.split()) >= 2
    }
    for macro in ("USE_SENSOR", "USE_BINARY_SENSOR", "USE_TEXT_SENSOR"):
        assert macro not in defined, f"entity-free config unexpectedly enabled {macro}"
    generated = (build / "src/main.cpp").read_text()
    assert "receive_duration_state" in generated, "generated config must call raw receive path"
    assert "publish_duration_state" not in generated, "entity-free config must not call serving"
    with tempfile.TemporaryDirectory(dir=BUILD) as prefs:
        run(
            [str(build / ".pioenvs" / NAME / "program")],
            env={**os.environ, "ESPHOME_PREFDIR": prefs},
        )
    print("PASS: entity-free raw-state receive/read host checks", flush=True)


if __name__ == "__main__":
    main()
