"""Actual entity-free high-ID TPDO passive raw receive/access checks."""
import json
import os
from pathlib import Path
import subprocess
import sys
import yaml

ROOT = Path(__file__).resolve().parents[1]
MODE = os.environ.get("SCOPE_TEST_MODE", "normal")
BUILD = ROOT / "tests/.esphome" / f"high-pdo-raw-{MODE}"
HIGH_TPDO = list(range(1281, 1289)) + list(range(1297, 1305))

checks = 0


def check(condition):
    global checks
    checks += 1
    assert condition


def command(label, args, timeout=600):
    original = label
    attempt = 1
    BUILD.mkdir(parents=True, exist_ok=True)
    while (BUILD / f"{label}.log").exists():
        attempt += 1
        label = f"{original}-attempt{attempt}"
    result = subprocess.run(args, text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=timeout)
    (BUILD / f"{label}.log").write_text(result.stdout)
    with (BUILD / "exits.jsonl").open("a") as log:
        log.write(json.dumps({"label": label, "command": args,
                              "exit": result.returncode}) + "\n")
    print(f"{label}: exit {result.returncode}", flush=True)
    if result.returncode:
        print(result.stdout[-12000:])
        raise SystemExit(result.returncode)


def host_checks():
    lambda_code = r'''
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      auto &core = *id(comfoair);
      check(bus.requests.empty() && bus.sent.empty(), "high passive setup sends no frame");
    '''
    for endpoint in range(1281, 1289):
        lambda_code += f'''
      bus.receive({endpoint}, std::vector<uint8_t>{{0x34, 0x12}});
      const auto *sample{endpoint} = core.get_raw_state(StateIdentity{{{endpoint}, true, 0, 0}});
      check(sample{endpoint} && sample{endpoint}->type == PdoType::UINT16 &&
            sample{endpoint}->value.raw == 0x1234 && sample{endpoint}->encoded_length == 2 &&
            sample{endpoint}->encoded[0] == 0x34 && sample{endpoint}->encoded[1] == 0x12 &&
            sample{endpoint}->identity.node == 1 && sample{endpoint}->identity.group == 1 &&
            sample{endpoint}->origin.can_id == (({endpoint}u << 14) | 0x41) &&
            sample{endpoint}->origin.extended && !sample{endpoint}->origin.remote_transmission_request,
            "high TPDO {endpoint} exact uint16 raw receive/access");
      check(core.sample_for_serve(StateIdentity{{{endpoint}, true, 0, 0}},
            sample{endpoint}->received_ms, sample{endpoint}->commit_id) == sample{endpoint},
            "high TPDO {endpoint} selected expose serves the same sample");
    '''
    for endpoint in range(1297, 1305):
        lambda_code += f'''
      bus.receive({endpoint}, 1);
      const auto *sample{endpoint} = core.get_raw_state(StateIdentity{{{endpoint}, true, 0, 0}});
      check(sample{endpoint} && sample{endpoint}->type == PdoType::BOOL &&
            sample{endpoint}->value.raw == 1 && sample{endpoint}->encoded_length == 1 &&
            sample{endpoint}->encoded[0] == 1 &&
            sample{endpoint}->identity.node == 1 && sample{endpoint}->identity.group == 1 &&
            sample{endpoint}->origin.can_id == (({endpoint}u << 14) | 0x41),
            "high TPDO {endpoint} exact bool raw receive/access");
    '''
    lambda_code += r'''
      for (uint16_t endpoint : {1281,1288,1297,1304}) {
        const auto *sample = core.get_raw_state(StateIdentity{endpoint, true, 0, 0});
        check(sample != nullptr, "all sampled high TPDO endpoints retain raw state");
      }
      check(bus.requests.empty() && bus.sent.empty(), "passive high receive sends no RTR/data");
      std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
    '''
    config = {
        "esphome": {
            "name": f"high-pdo-raw-{MODE}",
            "build_path": str(BUILD / f"high-pdo-raw-{MODE}"),
            "on_boot": [{"priority": -100, "then": [{"lambda": lambda_code}]}],
        },
        "host": {},
        "logger": {"level": "DEBUG"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [{"platform": "test_canbus", "id": "test_bus",
                    "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {
            "id": "comfoair", "canbus_id": "test_bus",
            "request_ids": [], "request_interval": "never",
            "pdo_selection": [
                {"endpoint": endpoint, "receive": "wildcard",
                 "cache": True, "expose": True} for endpoint in HIGH_TPDO
            ],
        },
    }
    flags = []
    if MODE == "asan":
        flags = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    if MODE == "bounds":
        flags = ["-fsanitize=bounds", "-fno-sanitize-recover=all",
                 "-D_GLIBCXX_ASSERTIONS"]
    if flags:
        config["esphome"]["build_flags"] = flags
    BUILD.mkdir(parents=True, exist_ok=True)
    path = BUILD / f"high-pdo-raw-{MODE}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    command(f"high-{MODE}-compile", [sys.executable, "-B", "-m", "esphome",
                                     "compile", str(path)])
    generated = BUILD / f"high-pdo-raw-{MODE}" / "src/esphome/core/defines.h"
    text = generated.read_text()
    check("ZEHNDER_PDO_RX_CAPACITY 16" in text)
    check("ZEHNDER_PDO_CACHE_CAPACITY 16" in text)
    check("USE_SENSOR" not in text and "USE_TEXT_SENSOR" not in text)
    binary = BUILD / f"high-pdo-raw-{MODE}" / ".pioenvs" / f"high-pdo-raw-{MODE}" / "program"
    command(f"high-{MODE}-execute", [str(binary)], timeout=30)


def main():
    host_checks()
    print(f"PASS: {checks} high TPDO passive raw checks ({MODE})")


if __name__ == "__main__":
    main()
