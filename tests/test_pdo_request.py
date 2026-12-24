"""Checked PDO request admission, catalogue projection and actual poll caller."""
import copy
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import yaml

ROOT = Path(__file__).resolve().parents[1]
COMPONENT = ROOT / "components/zehnder_comfoair_q"
BUILD = ROOT / "tests/.esphome" / f"pdo-request-{os.environ.get('SCOPE_TEST_MODE', 'normal')}"
MODE = os.environ.get("SCOPE_TEST_MODE", "normal")

DEFAULT_POLLING = [16, 49, 54, 55, 56, 65, 66, 67, 81, 82, 117, 118, 119,
                   120, 121, 122, 128, 129, 130, 192, 209, 210, 211, 212,
                   213, 214, 215, 216, 217, 218, 220, 221, 225, 227, 274,
                   275, 276, 277, 278, 290, 291, 292, 293, 294]
OPTIONAL_POLLING = [226, 230]
ESTABLISHED = set(DEFAULT_POLLING + OPTIONAL_POLLING)
HIGH_TPDO = set(range(1281, 1289)) | set(range(1297, 1305))
HIGH_INPUT = set(range(1024, 1032))
HIGH_UNREGISTERED = {1056, 1124, 1125, 1126, 1127}
checks = 0


def check(condition):
    global checks
    checks += 1
    assert condition


def spec(name, path):
    module_spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(module_spec)
    sys.modules[name] = module
    module_spec.loader.exec_module(module)
    return module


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


def pure_checks(compiler):
    documents = json.loads((COMPONENT / "pdo_definitions.json").read_text())
    rows = {row["id"]: row for document in documents.values()
            for row in document["pdo_definitions"]}
    check(len(rows) == 180)
    marked = {endpoint for endpoint, row in rows.items()
              if row.get("request_operation") == "rtr_actual"}
    check(marked == ESTABLISHED)
    check(len(marked) == 46)
    for endpoint, row in rows.items():
        check(row.get("request_operation") in (None, "rtr_actual"))
        if endpoint in marked:
            check(row["registration"] == "registered")
            check(row["oem_direction"] in ("tpdo", "both"))
            check("receive" in row["bridge_roles"])
            check(not row["conditional"])
    check(sum(endpoint in HIGH_TPDO for endpoint in rows) == 16)
    check(sum(endpoint in HIGH_INPUT for endpoint in rows) == 8)
    check(sum(endpoint in HIGH_UNREGISTERED for endpoint in rows) == 5)
    for endpoint in HIGH_TPDO | HIGH_INPUT | HIGH_UNREGISTERED:
        check(endpoint not in marked)
        check(rows[endpoint].get("request_operation") is None)
    for endpoint in HIGH_TPDO:
        check(rows[endpoint]["oem_direction"] == "tpdo")
        check("receive" in rows[endpoint]["bridge_roles"])
    for endpoint in HIGH_INPUT:
        check(rows[endpoint]["oem_direction"] == "rpdo")
        check(rows[endpoint]["bridge_roles"] == ["input"])
    for endpoint in HIGH_UNREGISTERED:
        check(rows[endpoint]["registration"] == "not-registered")

    class PackageLoader(yaml.SafeLoader):
        pass
    PackageLoader.add_constructor(
        "!include", lambda loader, node: None)
    package_ids = []
    for package, key in (
        ("packages/zehnder_comfoair_q.yml", "zehnder_comfoair_q"),
        ("packages/modulated_fan_speed.yml", "zehnder_comfoair_q"),
        ("packages/airflow_constraints.yml", "zehnder_comfoair_q"),
    ):
        loaded = yaml.load((ROOT / package).read_text(), Loader=PackageLoader)
        package_ids.extend(loaded[key]["request_ids"])
    check(set(package_ids) == ESTABLISHED)
    check(len(package_ids) == 46)

    definitions = compiler.request_definitions()
    check(len(definitions) == 180)
    by_endpoint = {definition.endpoint_id: definition for definition in definitions}
    check(set(by_endpoint) == set(rows))
    check(sum(definition.operation_established for definition in definitions) == 46)
    for endpoint in ESTABLISHED:
        check(by_endpoint[endpoint].operation_established)
        check(by_endpoint[endpoint].registered)
        check(by_endpoint[endpoint].receive_role)
        check(by_endpoint[endpoint].group_set == 1)
        check(by_endpoint[endpoint].registered_length ==
              rows[endpoint]["representation"]["width"])
    plan = compiler.compile_pdo_requests(DEFAULT_POLLING + OPTIONAL_POLLING)
    check(list(plan.request_ids) == DEFAULT_POLLING + OPTIONAL_POLLING)
    check(len(plan.definitions) == 180)
    check(compiler.compile_pdo_requests([]).request_ids == ())

    for invalid in ([1281], [1304], [1024], [1056], [1124], [16384], [-1],
                    [True], ["16"], [65, 1281], [65, 1024]):
        try:
            compiler.compile_pdo_requests(invalid)
        except compiler.PdoSelectionError:
            check(True)
        else:
            raise AssertionError(f"request list not rejected: {invalid}")

    for endpoint in (16, 81, 230):
        docs = copy.deepcopy(documents)
        row = next(r for d in docs.values() for r in d["pdo_definitions"]
                   if r["id"] == endpoint)
        del row["request_operation"]
        try:
            compiler.compile_pdo_requests([endpoint], docs)
        except compiler.PdoSelectionError:
            check(True)
        else:
            raise AssertionError("removed operation still requested")
    for endpoint in (1024, 1056):
        docs = copy.deepcopy(documents)
        row = next(r for d in docs.values() for r in d["pdo_definitions"]
                   if r["id"] == endpoint)
        row["request_operation"] = "rtr_actual"
        try:
            compiler.compile_pdo_requests([endpoint], docs)
        except compiler.PdoSelectionError:
            check(True)
        else:
            raise AssertionError("role/unregistered row promoted to request operation")
    docs = copy.deepcopy(documents)
    row = next(r for d in docs.values() for r in d["pdo_definitions"]
               if r["id"] == 16)
    row["request_operation"] = "invented"
    try:
        compiler.compile_pdo_requests([16], docs)
    except compiler.PdoSelectionError:
        check(True)
    else:
        raise AssertionError("unknown request operation accepted")


def schema_checks(component):
    from esphome import config_validation as cv
    for valid in ([], [16], DEFAULT_POLLING, DEFAULT_POLLING + OPTIONAL_POLLING,
                  [226, 230], [65, 67]):
        config = component.CONFIG_SCHEMA({"request_ids": valid})
        check(config["request_ids"] == valid)
    check(component.CONFIG_SCHEMA({})["request_ids"] == [])
    check(component.CONFIG_SCHEMA({"request_ids": 16})["request_ids"] == [16])
    for node in (1, 0x3F):
        check(component.CONFIG_SCHEMA({"local_node_id": node})["local_node_id"] == node)
    for node in (0, 0x40):
        try:
            component.CONFIG_SCHEMA({"local_node_id": node})
        except cv.Invalid:
            check(True)
        else:
            raise AssertionError(f"schema accepted invalid local node: {node}")
    for invalid in ([1281], [1304], [1024], [1056], [16384], [-1], [True],
                    ["16"], [65, 1281], 1281, 16384, True, "16"):
        try:
            component.CONFIG_SCHEMA({"request_ids": invalid})
        except cv.Invalid:
            check(True)
        else:
            raise AssertionError(f"schema accepted invalid request list: {invalid}")


def pure_cpp():
    BUILD.mkdir(parents=True, exist_ok=True)
    binary = BUILD / f"pdo_request_checks_{MODE}"
    flags = ["-std=c++20", "-Wall", "-Wextra", "-Werror"]
    if MODE == "asan":
        flags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    if MODE == "bounds":
        flags += ["-fsanitize=bounds", "-fno-sanitize-recover=all",
                  "-D_GLIBCXX_ASSERTIONS"]
    command("pure-compile", ["g++", *flags,
                             "-I", str(COMPONENT),
                             str(ROOT / "tests/pdo_request_checks.cpp"),
                             "-o", str(binary)])
    command("pure-run", [str(binary)])


def host_checks():
    code = r'''
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      check(bus.requests.empty() && bus.sent.empty(), "poll-only setup sends no frame");
      check(id(comfoair).set_request_ids({65, 1281}) ==
            PdoRequestStatus::NO_ESTABLISHED_OPERATION,
            "runtime whole-list validation rejects an unestablished high row");
      id(comfoair).update();
    '''
    after_invalid = r'''
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      check(bus.requests.size() == 2 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 0x2a) &&
            bus.requests[1].can_id == ((67u << 14) | 0x40 | 0x2a) &&
            bus.requests[0].remote_transmission_request &&
            bus.requests[1].remote_transmission_request,
            "rejected list leaves the prior ordered list and request timing");
      bus.requests.clear();
      check(id(comfoair).request_pdo(1281) ==
            PdoRequestStatus::NO_ESTABLISHED_OPERATION,
            "direct high TPDO request is rejected");
      check(id(comfoair).request_pdo(1024) == PdoRequestStatus::INPUT_ONLY,
            "direct input-only request is rejected");
      check(id(comfoair).request_pdo(0x4000) == PdoRequestStatus::INVALID_ENDPOINT,
            "direct endpoint above 0x3FFF is rejected");
      check(id(comfoair).request_pdo(9999) == PdoRequestStatus::UNKNOWN_ENDPOINT,
            "direct unknown endpoint is rejected");
      check(bus.requests.empty(), "rejected direct requests send no frame");
      check(id(comfoair).request_pdo(226) == PdoRequestStatus::OK &&
            bus.requests.size() == 1 &&
            bus.requests[0].can_id == ((226u << 14) | 0x40 | 0x2a),
            "established direct request sends the checked group1 identity");
      bus.requests.clear();
      check(id(comfoair).set_request_ids({65, 67}) == PdoRequestStatus::OK,
            "same-list setter is accepted as a no-op");
      id(comfoair).update();
      check(bus.requests.size() == 1 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 0x2a),
            "same-list setter preserves the first cycle step");
      check(id(comfoair).set_request_ids({65, 67}) == PdoRequestStatus::OK,
            "same-list setter remains a no-op during the delay");
      id(comfoair).update();
      check(bus.requests.size() == 1,
            "repeated update while cycle-active is ignored");
    '''
    after_same_list = r'''
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      check(bus.requests.size() == 2 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 0x2a) &&
            bus.requests[1].can_id == ((67u << 14) | 0x40 | 0x2a),
            "same-list setter and repeated update preserve exactly one cycle");
      bus.requests.clear();
      check(id(comfoair).set_request_ids({65, 67}) == PdoRequestStatus::OK,
            "same-list setup before replacement is accepted");
      id(comfoair).update();
      check(bus.requests.size() == 1,
            "active cycle starts with its first request");
      check(id(comfoair).set_request_ids({230}) == PdoRequestStatus::OK,
            "different valid list is accepted atomically");
      check(bus.requests.size() == 1,
            "different-list setter sends no frame");
      id(comfoair).update();
      check(bus.requests.size() == 2 &&
            bus.requests[1].can_id == ((230u << 14) | 0x40 | 0x2a),
            "next update starts exactly one fresh different-list cycle");
    '''
    after_different = r'''
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      check(bus.requests.size() == 2 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 0x2a) &&
            bus.requests[1].can_id == ((230u << 14) | 0x40 | 0x2a),
            "old continuation is cancelled; old 67 is not sent");
      bus.requests.clear();
      check(id(comfoair).set_request_ids({65, 67}) == PdoRequestStatus::OK,
            "new list for invalid-active scenario is accepted");
      id(comfoair).update();
      check(bus.requests.size() == 1,
            "invalid-active scenario starts with one request");
      check(id(comfoair).set_request_ids({65, 1281}) ==
            PdoRequestStatus::NO_ESTABLISHED_OPERATION,
            "invalid replacement during active cycle is rejected");
      check(bus.requests.size() == 1,
            "invalid replacement sends no frame");
      id(comfoair).update();
      check(bus.requests.size() == 1,
            "invalid replacement leaves cycle-active update ignored");
    '''
    after_invalid_active = r'''
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      check(bus.requests.size() == 2 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 0x2a) &&
            bus.requests[1].can_id == ((67u << 14) | 0x40 | 0x2a),
            "invalid replacement preserves the old list, index and timer");
      bus.requests.clear();
      check(id(comfoair).set_request_ids({65, 67}) == PdoRequestStatus::OK,
            "same-list clear scenario is accepted");
      id(comfoair).update();
      check(bus.requests.size() == 1,
            "clear scenario starts with its first request");
      check(id(comfoair).set_request_ids({}) == PdoRequestStatus::OK,
            "clear is accepted during the active cycle");
      check(bus.requests.size() == 1,
            "clear sends no frame and cancels the old continuation");
      id(comfoair).update();
      check(bus.requests.size() == 1,
            "empty list update during/after clear sends nothing");
    '''
    after_clear = r'''
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      check(bus.requests.size() == 1 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 0x2a),
            "clear cancels the old 67 continuation");
      bus.requests.clear();
      check(id(comfoair).set_request_ids({65, 67}) == PdoRequestStatus::OK,
            "restore is accepted after clear");
      check(bus.requests.empty(),
            "restore does not transmit until a normal update");
      id(comfoair).update();
      check(bus.requests.size() == 1 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 0x2a),
            "normal update starts the restored cycle once");
    '''
    after_restore = r'''
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      check(bus.requests.size() == 2 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 0x2a) &&
            bus.requests[1].can_id == ((67u << 14) | 0x40 | 0x2a),
            "restored cycle preserves order after one normal update");
      bus.requests.clear();
      check(id(comfoair).set_local_node_id(0) == PdoRequestStatus::INVALID_NODE,
            "runtime setter rejects node zero");
      check(id(comfoair).set_local_node_id(64) == PdoRequestStatus::INVALID_NODE,
            "runtime setter rejects node above 0x3F");
      check(id(comfoair).get_local_node_id() == 0x2a,
            "rejected runtime setter leaves the old valid node");
      check(id(comfoair).set_request_ids({65}) == PdoRequestStatus::OK,
            "single-endpoint list is accepted");
      id(comfoair).update();
      check(bus.requests.size() == 1 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 0x2a),
            "real poller uses the old valid node after rejected setters");
      bus.requests.clear();
      check(id(comfoair).set_local_node_id(1) == PdoRequestStatus::OK,
            "runtime setter accepts node 1");
      id(comfoair).update();
      check(bus.requests.size() == 1 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 1),
            "real poller uses accepted node 1");
      bus.requests.clear();
      check(id(comfoair).set_local_node_id(63) == PdoRequestStatus::OK,
            "runtime setter accepts node 63");
      check(id(comfoair).request_pdo(65) == PdoRequestStatus::OK &&
            bus.requests.size() == 1 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 63),
            "direct request uses accepted node 63");
      bus.requests.clear();
      check(id(comfoair).set_local_node_id(0) == PdoRequestStatus::INVALID_NODE,
            "later invalid node setter is rejected");
      check(id(comfoair).request_pdo(65) == PdoRequestStatus::OK &&
            bus.requests.size() == 1 &&
            bus.requests[0].can_id == ((65u << 14) | 0x40 | 63),
            "later rejected node setter leaves node 63 intact");
      check(bus.sent.empty(), "requests never become RPDO data writes");
      std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
    '''
    config = {
        "esphome": {
            "name": f"pdo-request-host-{MODE}",
            "build_path": str(BUILD / f"host-{MODE}"),
            "on_boot": [{"priority": -100, "then": [
                {"lambda": code},
                {"delay": "300ms"},
                {"lambda": after_invalid},
                {"delay": "300ms"},
                {"lambda": after_same_list},
                {"delay": "300ms"},
                {"lambda": after_different},
                {"delay": "300ms"},
                {"lambda": after_invalid_active},
                {"delay": "300ms"},
                {"lambda": after_clear},
                {"delay": "300ms"},
                {"lambda": after_restore},
            ]}],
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
            "request_ids": [65, 67], "request_interval": "never",
            "pdo_selection": [],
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
    path = BUILD / f"host-{MODE}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    command(f"host-{MODE}-compile", [sys.executable, "-B", "-m", "esphome",
                                    "compile", str(path)])
    generated = BUILD / f"host-{MODE}" / "src/main.cpp"
    text = generated.read_text()
    check("ZEHNDER_PDO_REQUEST_DEFINITIONS" in text)
    check("set_request_definitions" in text and "set_request_ids" in text)
    check("set_local_node_id(" in text)
    check("set_request_ids(std::vector<uint16_t>{65, 67})" in text)
    binary = BUILD / f"host-{MODE}" / ".pioenvs" / f"pdo-request-host-{MODE}" / "program"
    command(f"host-{MODE}-execute", [str(binary)], timeout=30)


def main():
    compiler = spec("pdo_request_test_compiler", COMPONENT / "selection_codegen.py")
    component = spec("pdo_request_real_component_schema", COMPONENT / "__init__.py")
    pure_checks(compiler)
    schema_checks(component)
    pure_cpp()
    host_checks()
    print(f"PASS: {checks} PDO request admission checks ({MODE})")


if __name__ == "__main__":
    main()
