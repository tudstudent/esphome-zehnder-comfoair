"""Fresh approved normal features/lifecycle of the actual common execution owner."""
import copy
import json
import os
from pathlib import Path
import subprocess
import sys
import yaml

ROOT = Path(__file__).resolve().parents[1]
MODE = os.environ.get("SCOPE_TEST_MODE", "normal")
BUILD = ROOT / "tests/.esphome" / ("common-owner-" + MODE)
BUILD.mkdir(parents=True, exist_ok=True)
FLAGS = {"normal": [], "asan": ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"],
         "bounds": ["-fsanitize=bounds", "-fno-sanitize-recover=all", "-D_GLIBCXX_ASSERTIONS"]}[MODE]


def command(label, argv, expected=0, timeout=600):
    result = subprocess.run([str(x) for x in argv], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
    (BUILD / (label + ".log")).write_bytes(result.stdout)
    with (BUILD / "exits.jsonl").open("a") as stream:
        stream.write(json.dumps(dict(label=label, argv=[str(x) for x in argv], exit=result.returncode, expected=0 if expected == 0 else "nonzero")) + "\n")
    print(label, result.returncode, flush=True)
    good = result.returncode == expected if expected == 0 else result.returncode != 0
    if not good:
        print(result.stdout.decode(errors="replace")[-16000:])
        raise SystemExit(1)


def base(name):
    return dict(esphome=dict(name=name, build_path=str(BUILD / name), build_flags=FLAGS), host={}, logger=dict(level="DEBUG"),
        external_components=[dict(source=dict(type="local", path=str(ROOT / "components"))),
                             dict(source=dict(type="local", path=str(ROOT / "tests/components")))],
        canbus=[dict(platform="test_canbus", id="test_bus", can_id=0, bit_rate="50kbps")],
        zehnder_comfoair_q=dict(id="comfoair", canbus_id="test_bus", request_ids=[], request_interval="never",
            on_frame=yaml.safe_load((ROOT / "packages/canbus.yml").read_text())["zehnder_comfoair_q"]["on_frame"],
            pdo_selection=[dict(endpoint=81, receive="wildcard", cache=True, expose=False)]))


def read_config(groups):
    return dict(id="reader", rmi_id="common_rmi", concurrency=1, groups=groups)


def property_group(unit=28, prop=3, part="actual"):
    return dict(peer=1, properties=[dict(profile="comfoair", unit=unit, subunit=1, property=prop,
                                       read_part=part, cache=True)])


def build_run(label, config):
    path = BUILD / (label + ".yaml")
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    command(label + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    emitted = BUILD / label / "src/esphome"
    defines = (emitted / "core/defines.h").read_text()
    if "zehnder_comfoair_rmi" not in config:
        assert not (emitted / "components/zehnder_comfoair_rmi").exists()
        assert not (emitted / "components/zehnder_comfoair_read").exists()
        assert "ZEHNDER_RMI_SESSION_CAPACITY" not in defines
    else:
        for module in ("zehnder_comfoair_rmi", "zehnder_comfoair_read"):
            for header in (ROOT / "components" / module).glob("*.h"):
                assert header.read_bytes() == (emitted / "components" / module / header.name).read_bytes()
    if "sensor" not in config:
        assert "USE_SENSOR" not in defines and "USE_TEXT_SENSOR" not in defines
    command(label + "-execute", [BUILD / label / ".pioenvs" / label / "program"], timeout=30)


raw_name = "owner-raw-" + MODE
raw = base(raw_name)
raw["zehnder_comfoair_rmi"] = dict(id="common_rmi", zehnder_id="comfoair")
raw["zehnder_comfoair_read"] = read_config([property_group(), property_group(part="range"), property_group(part="step"),
    dict(peer=1, operation="multi_get", properties=[dict(profile="comfoair", unit=26, subunit=1, property=4, cache=True, text_capacity=32)])])
raw["esphome"]["on_boot"] = [dict(priority=-100, then=[{"lambda": (ROOT / "tests/rmi_owner_normal_checks.cpp").read_text()}])]
build_run(raw_name, raw)

served_name = "owner-served-" + MODE
served = base(served_name)
served.update(yaml.safe_load((ROOT / "packages/reported-settings.yml").read_text()))
served["zehnder_comfoair_command"] = dict(id="commands", rmi_id="comfoair_rmi", concurrency=1, outcome_capacity=1,
    properties=dict(filter=dict(profile="comfoair", peer=1, unit=28, subunit=1, property=3)))
served["sensor"][0]["filters"] = [{"multiply": 2.0}]
served_code = r'''
    using namespace zehnder_comfoair_q;
    using esphome::test_canbus::check;
    auto &bus = *id(test_bus);
    check(bus.sent.empty(), "actual package and common owner have no startup TX");
    auto set_result = id(commands).submit("filter", CommandValue::u16(180), ExplicitCommandIntent::user_action());
    check(set_result.accepted(), "canonical property command replaces retired helper");
    check(bus.sent.size() == 1 && bus.sent.back().data[0] == 3 && bus.sent.back().data[1] == 28 &&
          bus.sent.back().data[3] == 3 && bus.sent.back().data[4] == 180,
          "canonical command preserves normal filter control payload");
    bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {});
    CommandSnapshot command_outcome;
    check(id(commands).consume_outcome(set_result.handle, command_outcome), "actual command consumer releases its outcome credit");
    check(id(reported_settings).request(0), "actual package filter read uses common owner");
    bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {180, 0});
    ZehnderComfoAirRead::Sample source;
    check(id(filter_lifetime_reported).state == 360 && id(reported_settings).copy_reported(0, source) && source.value.raw == 180,
          "normal serving filter changes presentation only, not exact source");
    check(id(reported_settings).request(1), "actual package temperature read");
    bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {2});
    check(id(temperature_passive_reported).state == 2, "temperature setting served from retained typed value");
    check(id(reported_settings).request(2), "actual package profile-mode read");
    bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {1});
    check(id(temperature_profile_mode_reported).state == 1, "profile-mode identity and logical value preserved without inversion");
    check(bus.sent.size() == 4 && bus.requests.empty(), "publication does not feed control or extra read traffic back");
    std::exit(esphome::test_canbus::failures ? 1 : 0);
'''
served["esphome"]["on_boot"] = [dict(priority=-100, then=[{"lambda": served_code}])]
build_run(served_name, served)

for case in ("deadline", "cancel"):
    name = "owner-" + case + "-" + MODE
    config = base(name)
    config["zehnder_comfoair_rmi"] = dict(id="common_rmi", zehnder_id="comfoair")
    config["zehnder_comfoair_read"] = read_config([property_group()])
    actions = [{"lambda": 'esphome::test_canbus::check(id(reader).request(0), "one normal explicit filter read starts");'}]
    if case == "deadline":
        actions.append({"delay": "1100ms"})
    else:
        actions.append({"lambda": 'esphome::test_canbus::check(id(reader).cancel(0), "one public local cancellation");'})
    status = "TIMEOUT" if case == "deadline" else "CANCELLED"
    actions.append({"lambda": f'''
        using namespace zehnder_comfoair_q;
        RmiOutcome outcome;
        ZehnderComfoAirRead::Sample sample;
        esphome::test_canbus::check(id(reader).copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::{status},
            "common owner delivers ordinary {case} outcome");
        esphome::test_canbus::check(!id(reader).copy_reported(0, sample) && id(test_bus).sent.size() == 1,
            "absence stays absent and no retry is issued");
        std::exit(esphome::test_canbus::failures ? 1 : 0);
    '''})
    config["esphome"]["on_boot"] = [dict(priority=-100, then=actions)]
    build_run(name, config)

if MODE == "normal":
    name = "owner-none-normal"
    config = base(name)
    config["esphome"]["on_boot"] = [dict(priority=-100, then=[{"lambda": '''
        esphome::test_canbus::check(id(test_bus).sent.empty() && id(test_bus).requests.empty(), "no selected RMI clients have no RMI state or TX");
        std::exit(esphome::test_canbus::failures ? 1 : 0);
    '''}])]
    build_run(name, config)
    for label, document in (("unused-owner", base("unused-owner")), ("all-disabled-owner", copy.deepcopy(raw))):
        document["zehnder_comfoair_rmi"] = dict(id="common_rmi", zehnder_id="comfoair")
        document["esphome"].pop("on_boot", None)
        if label == "all-disabled-owner":
            document["zehnder_comfoair_read"] = read_config([dict(enabled=False)])
            document["zehnder_comfoair_read"]["concurrency"] = 0
        path = BUILD / (label + ".yaml")
        path.write_text(yaml.safe_dump(document, sort_keys=False))
        command(label + "-configuration-rejected", [sys.executable, "-B", "-m", "esphome", "config", path], expected=1)
