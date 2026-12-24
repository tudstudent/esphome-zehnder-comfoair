"""Real entity-free ESPHome host generation, compilation and execution."""

from __future__ import annotations

import json
import os
import subprocess
import sys
from collections.abc import Sequence
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[1]
MODE = os.environ.get("SCOPE_TEST_MODE", "normal")
BUILD = ROOT / "tests/.esphome" / f"raw-host-{MODE}"
BUILD.mkdir(parents=True, exist_ok=True)


def command(label: str, args: Sequence[str], timeout: int = 300) -> None:
    """Execute one bounded host command and retain its log."""
    original = label
    attempt = 1
    while (BUILD / f"{label}.log").exists():
        attempt += 1
        label = f"{original}-attempt{attempt}"
    result = subprocess.run(args, check=False, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
    (BUILD / f"{label}.log").write_text(result.stdout)
    with (BUILD / "exits.jsonl").open("a") as log:
        log.write(json.dumps({"label": label, "command": args, "exit": result.returncode}) + "\n")
    print(f"{label}: exit {result.returncode}", flush=True)
    if result.returncode:
        print(result.stdout[-10000:])
        raise SystemExit(result.returncode)


checks = r"""
    using namespace zehnder_comfoair_q;
    using esphome::test_canbus::check;
    auto &bus = *id(test_bus);
    auto &core = *id(comfoair);
    const StateIdentity counter{230,true,0,0};
    const StateIdentity duration{81,true,0,0};
    check(!core.get_raw_state(counter) && !core.get_raw_state(duration), "raw missing is absent without entities");
    check(bus.sent.empty() && bus.requests.empty(), "raw setup has no TX");
    const auto before = millis();
    bus.receive(230, std::vector<uint8_t>{1,0,0,0,0,0,0,128});
    const auto after = millis();
    const auto *sample = core.get_raw_state(counter);
    check(sample && sample->representation == Representation::UINT64 && sample->value.raw == 0x8000000000000001ULL && !sample->value.is_signed,
          "real CAN receive shared numeric decode exact UINT64 raw read");
    check(sample && sample->encoded_length == 8 && sample->encoded[0] == 1 && sample->encoded[7] == 128,
          "raw encoded bytes remain exact");
    check(sample && sample->identity.node == 1 && !sample->identity.any_node && sample->identity.group == 1 &&
          sample->origin.can_id == ((230u << 14) | 0x41) && sample->origin.extended && !sample->origin.remote_transmission_request,
          "actual source/frame identity is stored separately from wildcard selector");
    check(sample && uint32_t(sample->received_ms-before) <= uint32_t(after-before), "receipt clock bounded by actual receive");
    check(raw_callback_count == 1, "one raw callback after one successful commit");
    check(core.get_raw_state({230,false,1,0}) == nullptr, "actual source identity is not configured wildcard read key");
    check(core.sample_for_serve(counter, sample ? sample->received_ms : 0, sample ? sample->commit_id : 0) == nullptr, "raw reads do not require expose permission");
    if (sample) {
      const auto previous = *sample;
      for (unsigned width=0; width<=8; ++width) {
        if (width==8) continue;
        bus.receive(230,std::vector<uint8_t>(width));
        const auto *unchanged = core.get_raw_state(counter);
        check(unchanged && unchanged->value.raw == previous.value.raw && unchanged->received_ms == previous.received_ms &&
              unchanged->encoded[7] == 128 && unchanged->origin.can_id == previous.origin.can_id,
              "malformed physical CAN width leaves all last-good fields unchanged");
      }
    }
    bus.receive(210, 0);
    check(core.get_raw_state({210,true,0,0}) == nullptr, "receive-only has no sample allocation");
    bus.receive(82,std::vector<uint8_t>{1,0,0,0});
    check(core.get_raw_state({82,true,0,0}) == nullptr, "unselected known source is not stored");
    check(raw_callback_count == 1, "malformed receive-only unselected frames do not notify stored consumers");
    bus.receive(81,std::vector<uint8_t>{0,0,0,0});
    check(core.get_raw_state(duration) && core.get_raw_state(duration)->value.raw == 0, "valid zero is not absence");
    check(raw_callback_count == 2, "second successful raw commit has exactly one callback");
    bus.receive(230,std::vector<uint8_t>{255,255,255,255,255,255,255,255});
    check(core.get_raw_state(counter)->value.raw == UINT64_MAX && raw_callback_count == 3, "all unsigned bits survive without float or processing");
    const uint32_t grouped_id = (230u << 14) | (0x80u << 6) | 2u;
    bus.receive_with_id(grouped_id, std::vector<uint8_t>{1,0,0,0,0,0,0,0});
    const auto *grouped_sample = core.get_raw_state(counter);
    check(grouped_sample && grouped_sample->value.raw == 1 && grouped_sample->identity.node == 2 &&
          grouped_sample->identity.group == 0x80 && grouped_sample->origin.can_id == grouped_id &&
          raw_callback_count == 4,
          "selected host real listener admits a non-bit0 group with exact provenance and callback");
    check(!core.set_pdo_selection({}), "selection is locked after setup");
    check(!core.add_pdo_commit_callback(nullptr,nullptr), "late/null raw listener rejected");
    core.update();
    check(bus.sent.empty() && bus.requests.empty(), "telemetry callbacks raw reads and update send no traffic for empty request_ids");
    std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
"""
callback = r"""
    using esphome::test_canbus::check;
    const auto *sample = id(comfoair).get_raw_state({endpoint,selection_any_node,selection_node,0});
    check(sample && sample->commit_id == commit_id && commit_id != 0 && sample->received_ms == received_ms && sample->identity.node == sample_node && sample->identity.group == sample_group,
          "raw callback reads already committed store with source/time by value");
    ++raw_callback_count;
"""


def run(empty: bool) -> None:
    """Build and execute one selected or empty configured host firmware."""
    name = f"raw-{MODE}-" + ("empty" if empty else "selected")
    code = (
        """
      id(test_bus).receive(81,std::vector<uint8_t>{1,0,0,0});
      esphome::test_canbus::check(id(comfoair).get_raw_state({81,true,0,0}) == nullptr,
          "zero-capacity production component ignores receive without entities");
      esphome::test_canbus::check(id(test_bus).sent.empty() && id(test_bus).requests.empty(), "zero selection no TX");
      std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
    """
        if empty
        else checks
    )
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "includes": [str(ROOT / "tests/raw_only_checks.h")],
            "on_boot": [{"priority": -100, "then": [{"lambda": code}]}],
        },
        "host": {},
        "logger": {"level": "DEBUG"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {
            "id": "comfoair",
            "canbus_id": "test_bus",
            "request_ids": [],
            "request_interval": "never",
            "pdo_selection": []
            if empty
            else [
                {"endpoint": 81, "receive": "wildcard", "cache": True, "expose": False},
                {"endpoint": 230, "receive": "wildcard", "cache": True, "expose": False},
                {"endpoint": 210, "receive": "wildcard", "cache": False, "expose": False},
            ],
        },
    }
    if not empty:
        config["zehnder_comfoair_q"]["on_pdo"] = [{"then": [{"lambda": callback}]}]
    flags = []
    if MODE == "asan":
        flags = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    if MODE == "bounds":
        flags = ["-fsanitize=bounds", "-fno-sanitize-recover=all", "-D_GLIBCXX_ASSERTIONS"]
    if flags:
        config["esphome"]["build_flags"] = flags
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    command(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", str(path)])
    generated = BUILD / name / "src/esphome/core/defines.h"
    assert "USE_SENSOR" not in generated.read_text() and "USE_TEXT_SENSOR" not in generated.read_text()
    assert not list((BUILD / name / "src/esphome/components").glob("*sensor*"))
    binary = BUILD / name / ".pioenvs" / name / "program"
    command(name + "-execute", [str(binary)], timeout=30)


if __name__ == "__main__":
    run(False)
    if MODE == "normal":
        run(True)
