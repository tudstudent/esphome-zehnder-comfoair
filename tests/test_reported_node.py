"""Maintained entity-free NODE ACTUAL coverage for established RMI reads.

This is backend/API coverage, not a shipped product package. The physical CAN bus
is the only fake; the common owner, read executor, reported store and existing
reported-settings/VERSION packages are the real ones.
"""
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys

import yaml

ROOT = Path(__file__).resolve().parents[1]
MODE = os.environ.get("SCOPE_TEST_MODE", "normal")
BUILD = ROOT / "tests/.esphome" / f"reported-node-{MODE}"
FLAGS = {
    "normal": [],
    "asan": ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"],
    "bounds": ["-fsanitize=bounds", "-fno-sanitize-recover=all",
               "-D_GLIBCXX_ASSERTIONS"],
}[MODE]

NODE_PROPERTIES = (1, 2, 3, 4, 5, 20)
TEXT_PROPERTIES = (4, 20)
NODE_GROUPS = [
    {"peer": 1, "properties": [{"profile": "comfoair", "unit": 1,
                                "subunit": 1, "property": property_id,
                                "cache": True, "expose": False,
                                **({"text_capacity": 32} if property_id in TEXT_PROPERTIES else {})}]}
    for property_id in NODE_PROPERTIES
]
NODE_SOURCES = [(1, 1, 1, property_id) for property_id in NODE_PROPERTIES]

checks = 0


def check(condition, message=""):
    global checks
    checks += 1
    if not condition:
        raise AssertionError(message or "check failed")


def run(label, argv, timeout=600):
    BUILD.mkdir(parents=True, exist_ok=True)
    original = label
    attempt = 1
    while (BUILD / f"{label}.log").exists():
        attempt += 1
        label = f"{original}-attempt{attempt}"
    result = subprocess.run([str(value) for value in argv], text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            timeout=timeout)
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


def expect_rejection(label, argv, needle, timeout=300):
    BUILD.mkdir(parents=True, exist_ok=True)
    original = label
    attempt = 1
    while (BUILD / f"{label}.log").exists():
        attempt += 1
        label = f"{original}-attempt{attempt}"
    result = subprocess.run([str(value) for value in argv], text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            timeout=timeout)
    (BUILD / f"{label}.log").write_text(result.stdout)
    with (BUILD / "exits.jsonl").open("a") as stream:
        stream.write(json.dumps({"label": label,
                                 "argv": [str(value) for value in argv],
                                 "exit": result.returncode,
                                 "expected": f"rejection containing {needle!r}"}) + "\n")
    print(f"{label}: exit {result.returncode} (expected rejection)", flush=True)
    check(result.returncode != 0, f"{label}: config must be rejected")
    check(needle in result.stdout, f"{label}: expected diagnostic")


def compiler():
    spec = importlib.util.spec_from_file_location(
        "node_read_codegen",
        ROOT / "components/zehnder_comfoair_read/read_codegen.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def loaded_yaml(path):
    return yaml.safe_load(path.read_text())


def composition_groups():
    reported = loaded_yaml(ROOT / "packages/reported-settings.yml")
    version = loaded_yaml(ROOT / "packages/version_readouts.yml")
    return (reported["zehnder_comfoair_read"]["groups"] +
            version["zehnder_comfoair_read"]["groups"] +
            NODE_GROUPS)


def plan_checks():
    module = compiler()
    plan = module.compile_reads(NODE_GROUPS, 1)
    capacities = plan["capacities"]
    check(capacities == {
        "selection": 6, "group": 6, "session": 1, "destination": 1,
        "reply": 32, "cache": 6, "sample": 32, "batch": 0, "text": 32,
        "request": 5, "wire_group": 0, "descriptor": 0,
        "descriptor_bytes": 0, "value": 1, "bitmap": 0, "bitmap_bytes": 0, "timer_evaluation": 0, "timer_evaluation_bytes": 0, "log": 0, "log_bytes": 0,
    }, f"canonical node capacities: {capacities}")
    check(capacities["reply"] == 32 and capacities["reply"] != 36,
          "reply is the per-transaction 32-byte TEXT layout, not a 36-byte sum")
    check(capacities["selection"] == len(NODE_SOURCES) == 6,
          "six maintained single ACTUAL selections")
    check(any(selection["property"] == 20 for selection in plan["selections"]),
          "verified NODE14 GET is admitted")
    for index, selection in enumerate(plan["selections"]):
        property_id = NODE_PROPERTIES[index]
        check(selection["peer"] == 1 and selection["unit"] == 1 and
              selection["subunit"] == 1 and selection["property"] == property_id,
              "selection source identity")
        check(selection["cache"] is True and selection["expose"] is False,
              "entity-free cached-only selection")
        check(selection["read_part"] == 0x10, "single ACTUAL part only")
        expected_text = 32 if property_id in TEXT_PROPERTIES else 0
        check(selection["text_capacity"] == expected_text,
              "explicit caller-local TEXT budget only on TEXT rows")
    for index, group in enumerate(plan["groups"]):
        check(group == {"peer": 1, "first": index, "count": 1,
                        "multi_get": False}, "one single GET group per source")
    try:
        bad = json.loads(json.dumps(NODE_GROUPS))
        del bad[3]["properties"][0]["text_capacity"]
        module.compile_reads(bad, 1)
    except ValueError as error:
        check("text needs an explicit local NUL-inclusive budget" in str(error),
              "missing TEXT budget rejection")
    else:
        raise AssertionError("TEXT without local budget was admitted")
    try:
        inadmissible = json.loads(json.dumps(NODE_GROUPS))
        inadmissible.append({"peer": 1, "properties": [{
            "profile": "comfoair", "unit": 1, "subunit": 1, "property": 8,
            "cache": True, "expose": False, "text_capacity": 32}]})
        module.compile_reads(inadmissible, 1)
    except ValueError as error:
        check("review-only/unresolved read is unavailable" in str(error),
              "known inadmissible row rejection")
    else:
        raise AssertionError("known review-only NODE row was admitted")

    composition = module.compile_reads(composition_groups(), 1)
    check(composition["capacities"] == {
        "selection": 16, "group": 16, "session": 1, "destination": 1,
        "reply": 32, "cache": 14, "sample": 32, "batch": 0, "text": 32,
        "request": 5, "wire_group": 0, "descriptor": 2,
        "descriptor_bytes": 8, "value": 4, "bitmap": 0, "bitmap_bytes": 0, "timer_evaluation": 0, "timer_evaluation_bytes": 0, "log": 0, "log_bytes": 0,
    }, f"canonical composition capacities: {composition['capacities']}")
    check(composition["capacities"]["reply"] == 32,
          "composed reply remains the canonical 32-byte layout")


def base_config(name, groups, actions, read_id="reader",
                read_rmi_id="read_rmi", composition_order=None,
                includes=None):
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "build_flags": FLAGS,
            "on_boot": [{"priority": -100, "then": actions}],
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
        },
    }
    if includes:
        config["esphome"]["includes"] = [str(path) for path in includes]
    if composition_order is None:
        config["zehnder_comfoair_rmi"] = {"id": read_rmi_id,
                                          "zehnder_id": "comfoair"}
        config["zehnder_comfoair_read"] = {
            "id": read_id, "rmi_id": read_rmi_id, "concurrency": 1,
            "groups": groups,
        }
    else:
        config["zehnder_comfoair_read"] = {
            "id": "reported_settings", "rmi_id": "comfoair_rmi",
            "concurrency": 1, "groups": NODE_GROUPS,
        }
    path = BUILD / f"{name}.yaml"
    BUILD.mkdir(parents=True, exist_ok=True)
    text = yaml.safe_dump(config, sort_keys=False)
    if composition_order is not None:
        text += "packages:\n"
        for key in composition_order:
            text += f"  {key}: !include {ROOT / 'packages' / (key + '.yml')}\n"
    path.write_text(text)
    return path


def generated_defines(name, expected):
    defines = (BUILD / name / "src/esphome/core/defines.h").read_text()
    for key, value in expected.items():
        check(f"{key} {value}" in defines, f"{name}: generated {key} == {value}")
    return defines


def generated_main_check(name, composition=False):
    main = (BUILD / name / "src/main.cpp").read_text()
    code_lines = [line for line in main.splitlines()
                  if not line.lstrip().startswith("//")]
    code = "\n".join(code_lines)
    for property_id in NODE_PROPERTIES:
        check(code.count(f"for_property({{1,1,1,{property_id}}},") == 1,
              f"{name}: generated node source {property_id}")
    for property_id in TEXT_PROPERTIES:
        line = next(line for line in code_lines
                    if f"for_property({{1,1,1,{property_id}}}," in line)
        check("32,true,false" in line,
              f"{name}: generated TEXT budget/cache/expose for property {property_id}")


def check_node_defines(name, plan):
    capacities = plan["capacities"]
    expected = {
        "ZEHNDER_READ_SELECTION_CAPACITY": capacities["selection"],
        "ZEHNDER_READ_GROUP_CAPACITY": capacities["group"],
        "ZEHNDER_READ_CACHE_CAPACITY": capacities["cache"],
        "ZEHNDER_READ_SAMPLE_CAPACITY": capacities["sample"],
        "ZEHNDER_READ_DESCRIPTOR_CAPACITY": capacities["descriptor"],
        "ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY": capacities["descriptor_bytes"],
        "ZEHNDER_READ_CALLBACK_CAPACITY": 0,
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
    defines = generated_defines(name, expected)
    check("USE_SENSOR" not in defines and "USE_TEXT_SENSOR" not in defines,
          "node-only coverage generates no entities")
    check(not list((BUILD / name / "src/esphome/components").glob("*sensor*")),
          "node-only coverage generates no sensor component")
    generated_main_check(name)


def run_node_only():
    plan = compiler().compile_reads(NODE_GROUPS, 1)
    name = "node-only"
    actions = [
        {"lambda": "node_coverage_test::absent(id(reader));"},
        {"lambda": "node_coverage_test::numeric(id(reader), *id(test_bus), 1, 0, \"explicit NODE property 1 GET\");"},
        {"delay": "1100ms"},
        {"lambda": "node_coverage_test::numeric(id(reader), *id(test_bus), 2, 255, \"explicit NODE property 2 GET\");"},
        {"delay": "1100ms"},
        {"lambda": "node_coverage_test::numeric(id(reader), *id(test_bus), 3, 1, \"explicit NODE property 3 GET\");"},
        {"delay": "1100ms"},
        {"lambda": "node_coverage_test::numeric(id(reader), *id(test_bus), 5, 254, \"explicit NODE property 5 GET\");"},
        {"delay": "1100ms"},
        {"lambda": "node_coverage_test::text(id(reader), *id(test_bus));"},
        {"delay": "1100ms"},
        {"lambda": "node_coverage_test::text_20_empty(id(reader), *id(test_bus));"},
        {"delay": "1100ms"},
        {"lambda": "node_coverage_test::text_20_bounded(id(reader), *id(test_bus));"},
        {"delay": "1100ms"},
        {"lambda": "node_coverage_test::text_20_over_budget(id(reader), *id(test_bus));"},
        {"delay": "1100ms"},
        {"lambda": "node_coverage_test::final_checks(id(reader), *id(test_bus));"},
        {"lambda": "std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);"},
    ]
    path = base_config(name, NODE_GROUPS, actions,
                       includes=[ROOT / "tests/reported_node_checks.h"])
    run(f"{name}-compile", [sys.executable, "-B", "-m", "esphome",
                            "compile", path])
    check_node_defines(name, plan)
    run(f"{name}-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


def run_composition(order):
    name = "composition-" + ("reported-version" if order[0] == "reported-settings"
                             else "version-reported")
    plan = compiler().compile_reads(composition_groups(), 1)
    code = (ROOT / "tests/reported_node_composition_checks.cpp").read_text()
    path = base_config(name, NODE_GROUPS, [{"lambda": code}],
                       composition_order=order)
    run(f"{name}-compile", [sys.executable, "-B", "-m", "esphome",
                            "compile", path])
    capacities = plan["capacities"]
    expected = {
        "ZEHNDER_READ_SELECTION_CAPACITY": capacities["selection"],
        "ZEHNDER_READ_GROUP_CAPACITY": capacities["group"],
        "ZEHNDER_READ_CACHE_CAPACITY": capacities["cache"],
        "ZEHNDER_READ_SAMPLE_CAPACITY": capacities["sample"],
        "ZEHNDER_READ_DESCRIPTOR_CAPACITY": capacities["descriptor"],
        "ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY": capacities["descriptor_bytes"],
        "ZEHNDER_READ_CALLBACK_CAPACITY": 1,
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
    generated_defines(name, expected)
    generated_main_check(name, composition=True)
    run(f"{name}-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


def config_denials():
    bad_groups = json.loads(json.dumps(NODE_GROUPS))
    del bad_groups[3]["properties"][0]["text_capacity"]
    path = base_config("reject-missing-text", bad_groups,
                       [{"lambda": "std::exit(0);"}])
    expect_rejection("reject-missing-text-config",
                     [sys.executable, "-B", "-m", "esphome", "config", path],
                     "text needs an explicit local NUL-inclusive budget")
    inadmissible = json.loads(json.dumps(NODE_GROUPS))
    inadmissible.append({"peer": 1, "properties": [{
        "profile": "comfoair", "unit": 1, "subunit": 1, "property": 8,
        "cache": True, "expose": False, "text_capacity": 32}]})
    path = base_config("reject-inadmissible", inadmissible,
                       [{"lambda": "std::exit(0);"}])
    expect_rejection("reject-inadmissible-config",
                     [sys.executable, "-B", "-m", "esphome", "config", path],
                     "review-only/unresolved read is unavailable")


def main():
    plan_checks()
    run_node_only()
    run_composition(["reported-settings", "version_readouts"])
    if MODE == "normal":
        run_composition(["version_readouts", "reported-settings"])
        config_denials()
    summary = f"PASS: {checks} NODE ACTUAL backend checks ({MODE})\n"
    (BUILD / "summary.txt").write_text(summary)
    print(summary, end="")


if __name__ == "__main__":
    main()
