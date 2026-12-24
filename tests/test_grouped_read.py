"""Real two-member grouped TEXT retrieval through the existing common RMI path."""
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

import yaml

ROOT = Path(__file__).resolve().parents[1]
MODE = os.environ.get("SCOPE_TEST_MODE", "normal")
BUILD = ROOT / "tests/.esphome" / f"grouped-read-{MODE}"
FLAGS = {
    "normal": [],
    "asan": ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"],
    "bounds": ["-fsanitize=bounds", "-fno-sanitize-recover=all",
               "-D_GLIBCXX_ASSERTIONS"],
}[MODE]

PAIR_GROUP = {
    "peer": 1,
    "operation": "multi_get",
    "properties": [
        {"profile": "comfoair", "unit": 0x01, "subunit": 1, "property": 0x14,
         "cache": True, "expose": False, "text_capacity": 32},
        {"profile": "comfoair", "unit": 0x1A, "subunit": 1, "property": 0x04,
         "cache": True, "expose": False, "text_capacity": 32},
    ],
}
PAIR_CAPACITIES = {
    "selection": 2, "group": 1, "session": 1, "destination": 1,
    "reply": 64, "cache": 2, "sample": 32, "descriptor": 0,
    "descriptor_bytes": 0, "value": 2, "batch": 2, "text": 32,
    "request": 10, "wire_group": 2, "bitmap": 0, "bitmap_bytes": 0, "timer_evaluation": 0, "timer_evaluation_bytes": 0, "log": 0, "log_bytes": 0,
}
COMPOSITION_CAPACITIES = {
    "selection": 12, "group": 11, "session": 1, "destination": 1,
    "reply": 64, "cache": 10, "sample": 32, "descriptor": 2,
    "descriptor_bytes": 8, "value": 4, "batch": 2, "text": 32,
    "request": 10, "wire_group": 2, "bitmap": 0, "bitmap_bytes": 0, "timer_evaluation": 0, "timer_evaluation_bytes": 0, "log": 0, "log_bytes": 0,
}

checks = 0


def check(condition, message=""):
    global checks
    checks += 1
    if not condition:
        raise AssertionError(message or "check failed")


def command(label, argv, timeout=600, cwd=ROOT):
    BUILD.mkdir(parents=True, exist_ok=True)
    original = label
    attempt = 1
    while (BUILD / f"{label}.log").exists():
        attempt += 1
        label = f"{original}-attempt{attempt}"
    result = subprocess.run([str(value) for value in argv], cwd=str(cwd),
                            text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=timeout)
    (BUILD / f"{label}.log").write_text(result.stdout)
    with (BUILD / "exits.jsonl").open("a") as stream:
        stream.write(json.dumps({"label": label,
                                 "argv": [str(value) for value in argv],
                                 "exit": result.returncode,
                                 "expected": "success"}) + "\n")
    print(f"{label}: exit {result.returncode}", flush=True)
    if result.returncode:
        print(result.stdout[-12000:])
        raise SystemExit(result.returncode)


def compiler():
    spec = importlib.util.spec_from_file_location(
        "grouped_read_codegen",
        ROOT / "components/zehnder_comfoair_read/read_codegen.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def package_groups():
    reported = yaml.safe_load((ROOT / "packages/reported-settings.yml").read_text())
    version = yaml.safe_load((ROOT / "packages/version_readouts.yml").read_text())
    return (reported["zehnder_comfoair_read"]["groups"] +
            version["zehnder_comfoair_read"]["groups"])


def plan_checks():
    module = compiler()
    pair = module.compile_reads([PAIR_GROUP], 1)
    check(pair["capacities"] == PAIR_CAPACITIES,
          f"canonical pair capacities: {pair['capacities']}")
    check(pair["groups"] == [{"peer": 1, "first": 0, "count": 2,
                              "multi_get": True}],
          "one real two-member multi_get group")
    check(pair["selections"][0]["property"] == 20,
          "first pair member property20")
    check(pair["selections"][1]["property"] == 4 and
          pair["selections"][1]["unit"] == 26,
          "second pair member unit0x1A/property4")
    composition = module.compile_reads(package_groups() + [PAIR_GROUP], 1)
    check(composition["capacities"] == COMPOSITION_CAPACITIES,
          f"canonical composition capacities: {composition['capacities']}")

    bad = json.loads(json.dumps(PAIR_GROUP))
    del bad["properties"][0]["text_capacity"]
    try:
        module.compile_reads([bad], 1)
    except ValueError as error:
        check("text needs an explicit local NUL-inclusive budget" in str(error),
              "missing first TEXT budget rejection")
    else:
        raise AssertionError("missing first TEXT budget admitted")
    bad = json.loads(json.dumps(PAIR_GROUP))
    del bad["properties"][1]["text_capacity"]
    try:
        module.compile_reads([bad], 1)
    except ValueError as error:
        check("text needs an explicit local NUL-inclusive budget" in str(error),
              "missing second TEXT budget rejection")
    else:
        raise AssertionError("missing second TEXT budget admitted")
    numeric = {"peer": 1, "operation": "multi_get", "properties": [
        {"profile": "comfoair", "unit": 0x1d, "subunit": 1, "property": 4,
         "cache": True, "expose": False},
        {"profile": "comfoair", "unit": 0x1d, "subunit": 1, "property": 8,
         "cache": True, "expose": False},
    ]}
    try:
        module.compile_reads([numeric], 1)
    except ValueError as error:
        check("multi-GET permission" in str(error),
              "numeric pair remains outside multi-GET permission")
    else:
        raise AssertionError("numeric pair admitted")
    over = json.loads(json.dumps(PAIR_GROUP))
    over["properties"][0]["text_capacity"] = 33
    try:
        module.compile_reads([over], 1)
    except ValueError as error:
        check("local text budget exceeds the accepted decode bound" in str(error),
              "over-budget TEXT capacity rejection")
    else:
        raise AssertionError("over-budget TEXT capacity admitted")
    get_pair = json.loads(json.dumps(PAIR_GROUP))
    get_pair["operation"] = "get"
    try:
        module.compile_reads([get_pair], 1)
    except ValueError as error:
        check("get needs one property" in str(error),
              "two-member get config rejection")
    else:
        raise AssertionError("two-member get admitted")


def pure_store():
    binary = BUILD / "grouped_store_checks"
    command("pure-store-compile", [
        "g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", *FLAGS,
        "-DZEHNDER_RMI_TEXT_CAPACITY=32", "-DZEHNDER_RMI_BATCH_CAPACITY=2",
        "-DZEHNDER_RMI_WIRE_GROUP_CAPACITY=2",
        "-I", ROOT, ROOT / "tests/grouped_store_checks.cpp", "-o", binary,
    ])
    command("pure-store-run", [binary])


def base_config(name, code, read_id, read_rmi_id, pair_only):
    canbus = yaml.safe_load((ROOT / "packages/canbus.yml").read_text())
    bus = canbus["canbus"][0]
    bus.update(platform="test_canbus", id="test_bus")
    del bus["tx_pin"], bus["rx_pin"]
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "build_flags": FLAGS,
            "includes": [str(ROOT / "tests/grouped_read_checks.h")],
            "on_boot": [{"priority": -100, "then": [{"lambda": code}]}],
        },
        "host": {}, "logger": {"level": "DEBUG"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [bus],
        "zehnder_comfoair_q": {
            "id": "comfoair", "canbus_id": "test_bus",
            "request_ids": [], "request_interval": "never",
        },
    }
    if pair_only:
        config["zehnder_comfoair_rmi"] = {"id": read_rmi_id,
                                          "zehnder_id": "comfoair"}
        config["zehnder_comfoair_read"] = {
            "id": read_id, "rmi_id": read_rmi_id, "concurrency": 1,
            "groups": [PAIR_GROUP],
        }
    else:
        config["zehnder_comfoair_read"] = {
            "id": "reported_settings", "rmi_id": "comfoair_rmi",
            "concurrency": 1, "groups": [PAIR_GROUP],
        }
    path = BUILD / f"{name}.yaml"
    BUILD.mkdir(parents=True, exist_ok=True)
    text = yaml.safe_dump(config, sort_keys=False)
    if not pair_only:
        text += "packages:\n"
        for key in read_rmi_id:
            text += f"  {key}: !include {ROOT / 'packages' / (key + '.yml')}\n"
    path.write_text(text)
    return path


def read_config(path):
    from esphome.config import read_config as esphome_read_config
    from esphome.core import CORE
    CORE.reset()
    CORE.config_path = path
    try:
        merged = esphome_read_config({})
    finally:
        CORE.reset()
    check(merged is not None, "configuration expands")
    return merged


def pair_group_index(merged):
    groups = merged["zehnder_comfoair_read"]["groups"]
    matches = []
    for index, group in enumerate(groups):
        properties = group.get("properties", [])
        if len(properties) != 2:
            continue
        keys = {(entry.get("unit"), entry.get("property")) for entry in properties}
        if keys == {(0x01, 0x14), (0x1A, 0x04)}:
            matches.append(index)
    check(len(matches) == 1, "exactly one configured pair group")
    return matches[0]


def check_defines(name, capacities, composition):
    defines = (BUILD / name / "src/esphome/core/defines.h").read_text()
    expected = {
        "ZEHNDER_READ_SELECTION_CAPACITY": capacities["selection"],
        "ZEHNDER_READ_GROUP_CAPACITY": capacities["group"],
        "ZEHNDER_READ_CACHE_CAPACITY": capacities["cache"],
        "ZEHNDER_READ_SAMPLE_CAPACITY": capacities["sample"],
        "ZEHNDER_READ_DESCRIPTOR_CAPACITY": capacities["descriptor"],
        "ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY": capacities["descriptor_bytes"],
        "ZEHNDER_READ_CALLBACK_CAPACITY": 1 if composition else 0,
        "ZEHNDER_RMI_READ_SESSION_CAPACITY": capacities["session"],
        "ZEHNDER_RMI_SESSION_CAPACITY": capacities["session"],
        "ZEHNDER_RMI_COMMAND_SESSION_CAPACITY": 0,
        "ZEHNDER_RMI_CONSUMER_CAPACITY": 1,
        "ZEHNDER_RMI_DESTINATION_CAPACITY": capacities["destination"],
        "ZEHNDER_RMI_REPLY_CAPACITY": capacities["reply"],
        "ZEHNDER_RMI_REQUEST_CAPACITY": capacities["request"],
        "ZEHNDER_RMI_BATCH_CAPACITY": capacities["batch"],
        "ZEHNDER_RMI_WIRE_GROUP_CAPACITY": capacities["wire_group"],
        "ZEHNDER_RMI_TEXT_CAPACITY": capacities["text"],
        "ZEHNDER_RMI_VALUE_CAPACITY": capacities["value"],
    }
    for key, value in expected.items():
        check(f"{key} {value}" in defines, f"{name}: generated {key} == {value}")
    if not composition:
        check("USE_SENSOR" not in defines and "USE_TEXT_SENSOR" not in defines,
              "pair-only reader has no entities")
        check(not list((BUILD / name / "src/esphome/components").glob("*sensor*")),
              "pair-only reader has no sensor component")


def check_main(name, plan, pair_index):
    main = (BUILD / name / "src/main.cpp").read_text()
    code = "\n".join(line for line in main.splitlines()
                     if not line.lstrip().startswith("//"))
    for line in code.splitlines():
        if "for_property({1,1,1,20}," in line:
            check("32,true,false" in line, "property20 TEXT budget/cache/expose")
        if "for_property({1,26,1,4}," in line:
            check("32,true,false" in line, "property4 TEXT budget/cache/expose")
    check(code.count("for_property({1,1,1,20},") == 1, "one generated property20 selection")
    check(code.count("for_property({1,26,1,4},") == 1, "one generated property4 selection")
    group = plan["groups"][pair_index]
    needle = f"{{{group['peer']},{group['first']},{group['count']},true}}"
    check(code.count(needle) == 1, f"generated pair group {needle}")


def run_pair():
    name = "pair-only"
    plan = compiler().compile_reads([PAIR_GROUP], 1)
    code = ("grouped_read_test::pair_only(id(pair_reader), *id(test_bus)); "
            "std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);")
    path = base_config(name, code, "pair_reader", "pair_rmi", True)
    command(f"{name}-compile", [sys.executable, "-B", "-m", "esphome",
                                "compile", path])
    check_defines(name, plan["capacities"], False)
    check_main(name, plan, 0)
    command(f"{name}-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


def run_composition(order):
    name = "composition-" + ("reported-version" if order[0] == "reported-settings"
                             else "version-reported")
    code = (ROOT / "tests/grouped_read_composition_checks.cpp").read_text()
    # The placeholder is replaced after the merged group order is derived.
    path = base_config(name, code, "reported_settings", order, False)
    merged = read_config(path)
    pair_index = pair_group_index(merged)
    plan = compiler().compile_reads(merged["zehnder_comfoair_read"]["groups"], 1)
    check(plan["capacities"] == COMPOSITION_CAPACITIES,
          f"{name}: composed plan {plan['capacities']}")
    code = code.replace("@PAIR_INDEX@", str(pair_index))
    path = base_config(name, code, "reported_settings", order, False)
    command(f"{name}-compile", [sys.executable, "-B", "-m", "esphome",
                                "compile", path])
    check_defines(name, plan["capacities"], True)
    check_main(name, plan, pair_index)
    command(f"{name}-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


def firmware_config():
    directory = BUILD / "firmware"
    directory.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(ROOT / "secrets.yaml.example", directory / "secrets.yaml")
    text = "external_components:\n  - source:\n      type: local\n" \
           f"      path: {ROOT / 'components'}\n    components:\n"
    for component in ("zehnder_comfoair_q", "zehnder_comfoair_rmi",
                      "zehnder_comfoair_read", "zehnder_comfoair_command"):
        text += f"      - {component}\n"
    text += "packages:\n"
    for label, path in (
        ("base", ROOT / "packages/base.yml"),
        ("board", ROOT / "boards/m5stack-atoms3.yml"),
    ):
        text += f"  {label}: !include {path}\n"
    text += "zehnder_comfoair_rmi:\n  id: comfoair_rmi\n  zehnder_id: comfoair\n"
    text += "zehnder_comfoair_read:\n  id: pair_reader\n  rmi_id: comfoair_rmi\n" \
            "  concurrency: 1\n  groups:\n    - peer: 1\n      operation: multi_get\n" \
            "      properties:\n" \
            "        - {profile: comfoair, unit: 0x01, subunit: 1, property: 0x14, cache: true, expose: false, text_capacity: 32}\n" \
            "        - {profile: comfoair, unit: 0x1A, subunit: 1, property: 0x04, cache: true, expose: false, text_capacity: 32}\n"
    path = directory / "grouped-read.yml"
    path.write_text(text)
    command("firmware-config", [sys.executable, "-B", "-m", "esphome",
                                "config", path], timeout=300, cwd=directory)


def main():
    plan_checks()
    pure_store()
    run_pair()
    run_composition(["reported-settings", "version_readouts"])
    if MODE == "normal":
        run_composition(["version_readouts", "reported-settings"])
        firmware_config()
    summary = f"PASS: {checks} grouped raw retrieval checks ({MODE})\n"
    (BUILD / "summary.txt").write_text(summary)
    print(summary, end="")


if __name__ == "__main__":
    main()
