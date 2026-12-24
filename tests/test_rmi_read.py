"""Fresh pure and actual entity-free ESPHome host tests of the read component."""
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import yaml

ROOT = Path(__file__).resolve().parents[1]
MODE = os.environ.get("SCOPE_TEST_MODE", "normal")
BUILD = ROOT / "tests/.esphome" / f"rmi-read-{MODE}"
BUILD.mkdir(parents=True, exist_ok=True)
FLAGS = {"normal": [], "asan": ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"],
         "bounds": ["-fsanitize=bounds", "-fno-sanitize-recover=all", "-D_GLIBCXX_ASSERTIONS"]}[MODE]


def run(label, argv, timeout=600):
    result = subprocess.run([str(x) for x in argv], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
    (BUILD / (label + ".log")).write_bytes(result.stdout)
    with (BUILD / "exits.jsonl").open("a") as stream:
        stream.write(json.dumps(dict(label=label, argv=[str(x) for x in argv], exit=result.returncode)) + "\n")
    print(label, result.returncode, flush=True)
    if result.returncode:
        print(result.stdout.decode(errors="replace")[-12000:])
        raise SystemExit(result.returncode)


pure = BUILD / "pure"
run("pure-compile", ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", *FLAGS,
    "-DZEHNDER_RMI_VALUE_CAPACITY=2", "-DZEHNDER_RMI_BATCH_CAPACITY=2", "-DZEHNDER_RMI_WIRE_GROUP_CAPACITY=2", "-DZEHNDER_RMI_TEXT_CAPACITY=16", "-DZEHNDER_RMI_REQUEST_CAPACITY=7",
    "-I", ROOT, ROOT / "tests/rmi_read_checks.cpp", "-o", pure])
run("pure-run", [pure])

spec = importlib.util.spec_from_file_location("read_codegen", ROOT / "components/zehnder_comfoair_read/read_codegen.py")
compiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compiler)
groups = [dict(peer=1, properties=[dict(profile="comfoair", unit=28, subunit=1, property=3, cache=True)]),
          dict(peer=1, properties=[dict(profile="comfoair", unit=29, subunit=1, property=4, cache=True)])]
plan = compiler.compile_reads(groups, 1)
assert plan["capacities"] == dict(selection=2, group=2, session=1, destination=1, reply=2, cache=2, sample=2, batch=0, text=0, request=5, wire_group=0, descriptor=0, descriptor_bytes=0, value=1, bitmap=0, bitmap_bytes=0, timer_evaluation=0, timer_evaluation_bytes=0, log=0, log_bytes=0)
try:
    compiler.compile_reads([dict(peer=1, properties=[dict(profile="comfoair", unit=29, subunit=1, property=p, cache=True) for p in (4,8)])], 1)
except ValueError as error:
    assert "multi-GET permission" in str(error)
else:
    raise AssertionError("numeric 0x1d:04/08 batch was incorrectly admitted")
assert compiler.compile_reads([dict(enabled=False)], 0)["capacities"]["session"] == 0
try:
    compiler.compile_reads([dict(peer=1, properties=[dict(profile="comfoair", unit=41, subunit=1, property=1)])], 1)
except ValueError:
    pass
else:
    raise AssertionError("unknown/unavailable logging property admitted")
print("read selection resource/safety checks PASS (not assertion-counted)", flush=True)
facts = json.loads((ROOT / "components/zehnder_comfoair_read/read_definitions.json").read_text())
assert len(facts["properties"]) == 169 and len(facts["peer_queries"]) == 96
admitted, denied = 0, 0
for fact in facts["properties"]:
    member = dict(profile=fact["profile"], unit=fact["unit"], subunit=fact["subunit_scope"].get("first", 0), property=fact["property"])
    if fact["type"] == "text":
        member["text_capacity"] = min(16, (fact.get("text") or {}).get("read_decode", {}).get("max_bytes") or 16)
    try:
        compiler.compile_reads([dict(peer=1, properties=[member])], 1)
        admitted += 1
    except ValueError:
        denied += 1
assert (admitted, denied) == (130, 39), (admitted, denied)
for query in facts["peer_queries"]:
    try:
        compiler.compile_reads([dict(peer=1, properties=[dict(peer_query=query["index"], subunit=1)])], 1)
    except ValueError as error:
        assert "review-only" in str(error)
    else:
        raise AssertionError("review-only peer was promoted")
for query in facts["read_constructors"]:
    try:
        compiler.compile_reads([dict(peer=1, properties=[dict(read_constructor=query["key"], subunit=1)])], 1)
    except ValueError as error:
        assert "procedure admission" in str(error)
    else:
        raise AssertionError("read procedure was silently changed into a property GET")
print("full fact admission: 169 properties (130 admitted/39 denied), 96 peer queries denied, 21 procedures retained/unsupported", flush=True)


def host(empty=False):
    name = f"read-{MODE}-" + ("zero" if empty else "selected")
    code = ("esphome::test_canbus::check(!id(reader).is_failed() && !id(reader).request(0) && !id(reader).cancel(0) && id(test_bus).sent.empty(),"
            '"configured empty reader remains usable without an owner or TX"); std::exit(esphome::test_canbus::failures ? 1 : 0);') if empty else (ROOT / "tests/read_host_checks.cpp").read_text()
    config = {
        "esphome": {"name": name, "build_path": str(BUILD / name), "build_flags": FLAGS,
                    "on_boot": [{"priority": -100, "then": [{"lambda": code}]}]},
        "host": {}, "logger": {"level": "DEBUG"},
        "external_components": [{"source": {"type": "local", "path": str(ROOT / "components")}},
                                {"source": {"type": "local", "path": str(ROOT / "tests/components")}}],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {"id": "comfoair", "canbus_id": "test_bus", "request_ids": [], "request_interval": "never",
                               "pdo_selection": [{"endpoint": 81, "receive": "wildcard", "cache": True, "expose": False}]},
        "zehnder_comfoair_read": {"id": "reader", "rmi_id": "read_rmi", "concurrency": 0 if empty else 1,
                                  "groups": [] if empty else groups + [dict(peer=1, operation="multi_get", properties=[dict(
                                      profile="comfoair", unit=26, subunit=1, property=4, cache=True, text_capacity=16)])]},
    }
    if empty:
        config["zehnder_comfoair_read"].pop("rmi_id", None)
    else:
        config["zehnder_comfoair_rmi"] = {"id": "read_rmi", "zehnder_id": "comfoair"}
        config["zehnder_comfoair_command"] = dict(id="commands", rmi_id="read_rmi", concurrency=1, outcome_capacity=1,
            properties=dict(filter=dict(profile="comfoair", peer=1, unit=28, subunit=1, property=3)))
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    emitted = BUILD / name / "src/esphome"
    defines = (emitted / "core/defines.h").read_text()
    assert "USE_SENSOR" not in defines and "USE_TEXT_SENSOR" not in defines
    for header in (ROOT / "components/zehnder_comfoair_read").glob("*.h"):
        assert header.read_bytes() == (emitted / "components/zehnder_comfoair_read" / header.name).read_bytes()
    run(name + "-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


host()
if MODE == "normal":
    host(True)


def served():
    name = f"read-{MODE}-served"
    config = {
        "esphome": {"name": name, "build_path": str(BUILD / name), "build_flags": FLAGS},
        "host": {}, "logger": {"level": "DEBUG"},
        "external_components": [{"source": {"type": "local", "path": str(ROOT / "components")}},
                                {"source": {"type": "local", "path": str(ROOT / "tests/components")}}],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {"id": "comfoair", "canbus_id": "test_bus", "request_ids": [], "request_interval": "never"},
    }
    # Read the actual opt-in package, not a second hand-written expected binding.
    package = yaml.safe_load((ROOT / "packages/reported-settings.yml").read_text())
    config.update(package)
    config["sensor"][0]["filters"] = [{"multiply": 2.0}]
    first = r'''
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      check(id(test_bus).sent.empty(), "actual reported package has no default polling TX");
      check(id(reported_settings).request(0), "actual opt-in package GET");
      id(test_bus).receive_frame(make_rmi_response_expectation(id(test_bus).sent.back().can_id), {0xfe, 0xff});
      check(id(filter_lifetime_reported).state == 131068, "real entity optional processing receives stored reported value");
      ZehnderComfoAirRead::Sample snapshot;
      check(id(reported_settings).copy_reported(0, snapshot) && snapshot.encoded[0] == 0xfe && snapshot.encoded[1] == 0xff,
            "entity filter leaves exact reported source untouched");
      check(id(reported_settings).request(1), "actual opt-in package temperature GET");
      id(test_bus).receive_frame(make_rmi_response_expectation(id(test_bus).sent.back().can_id), {2});
      check(id(reported_settings).request(2), "actual opt-in package temperature profile mode GET");
      id(test_bus).receive_frame(make_rmi_response_expectation(id(test_bus).sent.back().can_id), {1});
      check(id(temperature_passive_reported).state == 2 && id(temperature_profile_mode_reported).state == 1,
            "actual optional separately requested setting serving bindings");
      check(id(test_bus).sent.size() == 3, "publication and filters do not feed commands back");
    '''
    delayed = r'''
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      check(id(reported_settings).request(0), "new explicit read after lease cooldown");
      id(test_bus).receive_frame(make_rmi_response_expectation(id(test_bus).sent.back().can_id), {1,0});
      ZehnderComfoAirRead::Sample sample;
      check(!id(reported_settings).copy_for_serve(0, 1, sample), "delayed old event cannot serve a newer sample");
      check(!serve_reported_numeric(id(reported_settings), 0, 1, id(filter_lifetime_reported)),
            "stale serving event does not republish last-good state");
      check(id(filter_lifetime_reported).state == 2 && id(reported_settings).copy_reported(0, sample) && sample.encoded[0] == 1,
            "latest exact sample and processed output stay distinct after delayed work");
      check(id(test_bus).sent.size() == 4, "delayed serving emits no TX");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    '''
    config["esphome"]["on_boot"] = [{"priority": -100, "then": [{"lambda": first}, {"delay": "1100ms"}, {"lambda": delayed}]}]
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    run(name + "-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


served()
