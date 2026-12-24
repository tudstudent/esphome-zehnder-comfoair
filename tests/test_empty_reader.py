"""Focused ordinary E-F1 schema/native regression, not the broad protocol suite."""
import copy
import json
import os
from pathlib import Path
import subprocess
import sys
import yaml

ROOT = Path(__file__).resolve().parents[1]
MODE = os.environ.get("SCOPE_TEST_MODE", "normal")
BUILD = ROOT / "tests/.esphome" / ("empty-reader-" + MODE)
BUILD.mkdir(parents=True, exist_ok=True)
FLAGS = {"normal": [], "asan": ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"],
         "bounds": ["-fsanitize=bounds", "-fno-sanitize-recover=all", "-D_GLIBCXX_ASSERTIONS"]}[MODE]


def command(label, argv, reject=False):
    result = subprocess.run([str(x) for x in argv], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=600)
    (BUILD / (label + ".log")).write_bytes(result.stdout)
    with (BUILD / "exits.jsonl").open("a") as stream:
        stream.write(json.dumps(dict(label=label, argv=[str(x) for x in argv], exit=result.returncode, expected="nonzero" if reject else 0)) + "\n")
    print(label, result.returncode, flush=True)
    if (result.returncode == 0) == reject:
        print(result.stdout.decode(errors="replace")[-16000:])
        raise SystemExit(1)


def base(name):
    return dict(esphome=dict(name=name, build_path=str(BUILD / name), build_flags=FLAGS), host={}, logger=dict(level="DEBUG"),
        external_components=[dict(source=dict(type="local", path=str(ROOT / "components"))),
                             dict(source=dict(type="local", path=str(ROOT / "tests/components")))],
        canbus=[dict(platform="test_canbus", id="test_bus", can_id=0, bit_rate="50kbps")],
        zehnder_comfoair_q=dict(id="comfoair", canbus_id="test_bus", request_ids=[], request_interval="never",
            on_frame=yaml.safe_load((ROOT / "packages/canbus.yml").read_text())["zehnder_comfoair_q"]["on_frame"]))


def build_run(name, config, owner=False, reader=True):
    path = BUILD / (name + ".yaml")
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    command(name + "-schema", [sys.executable, "-B", "-m", "esphome", "config", path])
    command(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    emitted = BUILD / name / "src/esphome"
    main = (emitted.parent / "main.cpp").read_text()
    defines = (emitted / "core/defines.h").read_text()
    assert ("USE_ZEHNDER_COMFOAIR_RMI_OWNER" in defines) == owner
    assert ("::ZehnderComfoAirRmi" in main) == owner
    if "zehnder_comfoair_q" in config:
        assert "configure_frame_listeners(3)" in main if owner else "configure_frame_listeners(2)" in main
    else:
        assert "configure_frame_listeners(" not in main
    if not owner:
        assert "ZEHNDER_RMI_SESSION_CAPACITY" not in defines
        assert "ZEHNDER_RMI_TEXT_CAPACITY" not in defines
    if reader:
        assert "::ZehnderComfoAirRead" in main
        for module in ("zehnder_comfoair_rmi", "zehnder_comfoair_read"):
            for header in (ROOT / "components" / module).glob("*.h"):
                assert header.read_bytes() == (emitted / "components" / module / header.name).read_bytes()
    else:
        assert not (emitted / "components/zehnder_comfoair_rmi").exists()
        assert not (emitted / "components/zehnder_comfoair_read").exists()
    command(name + "-run", [BUILD / name / ".pioenvs" / name / "program"])


for case in ("empty", "disabled"):
    name = case + "-reader-" + MODE
    config = base(name)
    config["zehnder_comfoair_read"] = dict(id="reader", concurrency=0, groups=[] if case == "empty" else [dict(enabled=False)])
    config["esphome"]["on_boot"] = [dict(priority=-100, then=[{"lambda": (ROOT / "tests/empty_reader_checks.cpp").read_text()}])]
    build_run(name, config)

name = "active-reader-" + MODE
active = base(name)
active.update(yaml.safe_load((ROOT / "packages/reported-settings.yml").read_text()))
active["sensor"][0]["filters"] = [{"multiply": 2.0}]
active["esphome"]["on_boot"] = [dict(priority=-100, then=[{"lambda": r'''
    using namespace zehnder_comfoair_q;
    using esphome::test_canbus::check;
    auto &bus = *id(test_bus);
    check(bus.sent.empty(), "active configuration still has no startup TX");
    check(id(reported_settings).request(0), "normal active ACTUAL read starts through owner");
    bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {180, 0});
    ZehnderComfoAirRead::Sample source;
    check(id(reported_settings).copy_reported(0, source) && source.value.raw == 180 && source.encoded[0] == 180 &&
          id(filter_lifetime_reported).state == 360, "active typed store/raw copy/serving filter remain independent");
    const auto actual_commit = source.commit_id;
    check(id(reported_settings).request(3), "individual RANGE read remains admitted");
    bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {180, 0, 0, 0, 244, 1, 1, 0});
    ZehnderComfoAirRead::Descriptor descriptor;
    check(id(reported_settings).copy_descriptor(3, descriptor) && descriptor.read_part == RmiGetType::RANGE && descriptor.maximum.raw == 500,
          "normal typed RANGE result stays separate");
    check(id(reported_settings).request(4), "individual STEP read remains admitted");
    bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id), {180, 0, 0, 0, 244, 1, 1, 0});
    check(id(reported_settings).copy_descriptor(4, descriptor) && descriptor.read_part == RmiGetType::STEP && descriptor.step.raw == 1,
          "normal typed STEP identity retained");
    check(id(reported_settings).copy_reported(0, source) && source.value.raw == 180 && source.commit_id == actual_commit,
          "descriptor state does not replace ACTUAL");
    check(bus.sent.size() == 3 && bus.requests.empty(), "active reception/serving adds no feedback TX");
    std::printf("ACTIVE_LAYOUT reader_bytes=%zu owner_bytes=%zu source_slots=%u descriptor_slots=%u session_slots=%u text_capacity=%zu\n",
          sizeof(*id(reported_settings)), sizeof(*id(comfoair_rmi)), unsigned(ZEHNDER_READ_CACHE_CAPACITY),
          unsigned(ZEHNDER_READ_DESCRIPTOR_CAPACITY), unsigned(ZEHNDER_RMI_SESSION_CAPACITY), REPRESENTATION_MAX_TEXT);
    std::exit(esphome::test_canbus::failures ? 1 : 0);
'''}])]
build_run(name, active, owner=True)

if MODE == "normal":
    name = "no-optional-clients-normal"
    config = base(name)
    config["esphome"]["on_boot"] = [dict(priority=-100, then=[{"lambda": '''
        esphome::test_canbus::check(id(test_bus).sent.empty() && id(test_bus).requests.empty(), "omitted clients still have no RMI state/TX");
        std::exit(esphome::test_canbus::failures ? 1 : 0);
    '''}])]
    build_run(name, config, reader=False)
    name = "empty-reader-no-root-normal"
    config = base(name)
    del config["canbus"], config["zehnder_comfoair_q"]
    config["zehnder_comfoair_read"] = dict(id="reader", concurrency=0, groups=[])
    config["esphome"]["on_boot"] = [dict(priority=-100, then=[{"lambda": '''
        using namespace zehnder_comfoair_q;
        ZehnderComfoAirRead::Sample source;
        ZehnderComfoAirRead::Descriptor descriptor;
        RmiOutcome outcome;
        if (id(reader).is_failed() || id(reader).request(0) || id(reader).cancel(0) ||
            id(reader).copy_reported(0, source) || id(reader).copy_descriptor(0, descriptor) ||
            id(reader).copy_outcome(0, outcome)) std::exit(1);
        std::printf("PASS: pure canonical headers and empty reader ID/API need no configured CAN root or owner\\n");
        std::exit(0);
    '''}])]
    build_run(name, config)
    unused = base("unused-owner")
    unused["zehnder_comfoair_rmi"] = dict(id="common_rmi", zehnder_id="comfoair")
    missing = base("missing-active-owner")
    missing["zehnder_comfoair_read"] = dict(id="reader", concurrency=1, groups=[dict(peer=1, properties=[dict(profile="comfoair", unit=28, subunit=1, property=3)])])
    for label, config in (("unused-explicit-owner", unused), ("nonempty-missing-parent", missing)):
        path = BUILD / (label + ".yaml")
        path.write_text(yaml.safe_dump(config, sort_keys=False))
        command(label + "-rejected", [sys.executable, "-B", "-m", "esphome", "config", path], reject=True)
