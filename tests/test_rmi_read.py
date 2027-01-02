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
    "-DZEHNDER_READ_VALUE_CAPACITY=4", "-DZEHNDER_READ_BATCH_CAPACITY=2", "-DZEHNDER_READ_WIRE_GROUP_CAPACITY=2", "-DZEHNDER_READ_TEXT_CAPACITY=16", "-DZEHNDER_READ_REQUEST_CAPACITY=16",
    "-I", ROOT, ROOT / "tests/rmi_read_checks.cpp", "-o", pure])
run("pure-run", [pure])

read_component = ROOT / "components/zehnder_comfoair_read"
assert not (read_component / "read_definitions.json").exists()
assert not (read_component / "representation.h").exists()
assert not (read_component / "rmi_read.h").exists()
compiler_source = (read_component / "read_codegen.py").read_text()
assert "load_protocol_declarations" in compiler_source and "declaration_validation.py" in compiler_source

spec = importlib.util.spec_from_file_location("read_codegen", read_component / "read_codegen.py")
compiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compiler)
groups = [dict(peer=1, properties=[dict(profile="comfoair", unit=28, subunit=1, property=3, cache=True)]),
          dict(peer=1, properties=[dict(profile="comfoair", unit=29, subunit=1, property=4, cache=True)])]
plan = compiler.compile_reads(groups, 1)
assert plan["capacities"] == dict(selection=2, group=2, session=1, destination=1, reply=2, cache=2, sample=2, batch=0, text=0, request=5, wire_group=0, descriptor=0, descriptor_bytes=0, value=1)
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
facts = compiler.load_read_declarations()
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
assert (admitted, denied) == (127, 42), (admitted, denied)
# Known side-effecting RF GET and unresolved 1D/8 must not be selectable.
for unit, prop, fragment in ((0x1b, 2, "side-effecting"), (0x1d, 8, "unresolved")):
    try:
        compiler.compile_reads([dict(peer=1, properties=[dict(
            profile="comfoair", unit=unit, subunit=1, property=prop)])], 1)
    except ValueError as error:
        assert fragment in str(error), str(error)
    else:
        raise AssertionError(f"blocked read admitted: {unit:#x}/{prop:#x}")
# Other reset-capable / mutating-reset reads remain denied.
try:
    compiler.compile_reads([dict(peer=1, properties=[dict(
        profile="comfoair", unit=25, subunit=1, property=2)])], 1)
except ValueError:
    pass
else:
    raise AssertionError("reset-capable preheater property admitted")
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
print("full shared fact admission: 169 properties (127 admitted/42 denied), RF side-effect and unresolved 1D/8 denied, 96 peer queries denied, 21 procedures retained/unsupported", flush=True)


def host(empty=False):
    name = f"read-{MODE}-" + ("zero" if empty else "selected")
    code = ("esphome::test_canbus::check(!id(reader).request(0) && id(test_bus).sent.empty(),"
            '"empty optional reader has no sessions and no TX"); std::exit(esphome::test_canbus::failures ? 1 : 0);') if empty else (ROOT / "tests/read_host_checks.cpp").read_text()
    config = {
        "esphome": {"name": name, "build_path": str(BUILD / name), "build_flags": FLAGS,
                    "includes": [str(ROOT / "tests/read_test_helpers.h")],
                    "on_boot": [{"priority": -100, "then": [{"lambda": code}]}]},
        "host": {}, "logger": {"level": "DEBUG"},
        "external_components": [{"source": {"type": "local", "path": str(ROOT / "components")}},
                                {"source": {"type": "local", "path": str(ROOT / "tests/components")}}],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {"id": "comfoair", "canbus_id": "test_bus",
                               "pdo_selection": [{"endpoint": 81, "receive": "wildcard", "cache": True, "expose": False}]},
        "zehnder_comfoair_read": {"id": "reader", "zehnder_id": "comfoair", "concurrency": 0 if empty else 1,
                                  "groups": [] if empty else groups + [dict(peer=1, operation="multi_get", properties=[dict(
                                      profile="comfoair", unit=26, subunit=1, property=4, cache=True, text_capacity=16)])]},
    }
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    emitted = BUILD / name / "src/esphome"
    defines = (emitted / "core/defines.h").read_text()
    assert "USE_SENSOR" not in defines and "USE_TEXT_SENSOR" not in defines
    generated = (BUILD / name / "src/main.cpp").read_text()
    expected_listeners = 1 if empty else 2
    assert f"if (!comfoair->configure_frame_listeners({expected_listeners})) comfoair->mark_failed();" in generated
    for header in (ROOT / "components/zehnder_comfoair_read").glob("*.h"):
        assert header.read_bytes() == (emitted / "components/zehnder_comfoair_read" / header.name).read_bytes()
    run(name + "-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


host()
if MODE == "normal":
    host(True)


def callbacks():
    """Real host: per-source callbacks/ids, stale tokens, reentry gating,
    repeated groups, exhausted legacy guard failure and enabled listener count."""
    name = f"read-{MODE}-callbacks"
    config = {
        "esphome": {"name": name, "build_path": str(BUILD / name), "build_flags": FLAGS,
                    "includes": [str(ROOT / "tests/read_test_helpers.h"),
                                 str(ROOT / "tests/read_callback_checks.h")]},
        "host": {}, "logger": {"level": "DEBUG"},
        "external_components": [{"source": {"type": "local", "path": str(ROOT / "components")}},
                                {"source": {"type": "local", "path": str(ROOT / "tests/components")}}],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {"id": "comfoair", "canbus_id": "test_bus"},
        "zehnder_comfoair_read": {
            "id": "reader", "zehnder_id": "comfoair", "concurrency": 3,
            "groups": [
                dict(peer=1, properties=[dict(profile="comfoair", unit=28, subunit=1, property=3,
                                               cache=True, expose=True)]),
                dict(peer=1, properties=[dict(profile="comfoair", unit=29, subunit=1, property=4,
                                               cache=True, expose=True)]),
                dict(peer=1, properties=[dict(profile="comfoair", unit=28, subunit=1, property=2,
                                               cache=True, expose=True)]),
            ],
            "on_reported": [{"then": [{"lambda": """
                zehnder_read_test::record_callback(index, commit_id);
                zehnder_read_test::reentry_request_result = id(reader).request(0);
                zehnder_read_test::reentry_cancel_result = id(reader).cancel(index);
            """}]}],
        },
    }
    first = r'''
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      auto &readcore = *id(reader);
      check(bus.sent.empty(), "no startup/automatic read TX");
      check(readcore.request(0) && readcore.request(1) && readcore.request(2),
            "three concurrent explicit peer-1 reads start within the legacy lane budget");
      check(bus.sent.size() == 3, "three request frames sent");
      // All read sequences 0..2 are active; the first legacy control takes the
      // remaining lane, the next is refused without transmitting a frame.
      check(id(comfoair).set_filter_lifetime(180), "legacy control takes the free fourth sequence");
      const auto sent_after_first_legacy = bus.sent.size();
      check(sent_after_first_legacy == 4, "legacy control frame sent on the free lane");
      check(!id(comfoair).set_filter_lifetime(181), "second legacy control refused when all sequences are active/held");
      check(bus.sent.size() == sent_after_first_legacy, "refused guard sends no frame with a colliding sequence");
      // Reply each read; callbacks fire per accepted source with that source's
      // own commit identity, never one shared group token.
      bus.receive_frame(response_id(bus.sent[0].can_id), {0xfe, 0xff});
      check(zehnder_read_test::callback_count == 1 && zehnder_read_test::callback_indices[0] == 0 &&
            zehnder_read_test::callback_ids[0] != 0, "first accepted source callback with own id");
      const auto id0 = zehnder_read_test::callback_ids[0];
      zehnder_read_test::first_id = id0;
      ZehnderComfoAirRead::Sample sample;
      check(!zehnder_read_test::reentry_request_result && !zehnder_read_test::reentry_cancel_result,
            "callback reentry request/cancel is refused while dispatching");
      check(readcore.copy_for_serve(0, id0, sample) && sample.source == ReadSource{1, 28, 1, 3} &&
            sample.value.raw == 0xfffe, "accepted callback snapshot serves its own source");
      bus.receive_frame(response_id(bus.sent[1].can_id), {2});
      check(zehnder_read_test::callback_count == 2 && zehnder_read_test::callback_indices[1] == 1 &&
            zehnder_read_test::callback_ids[1] != id0, "second grouped source gets distinct commit identity");
      const auto id1 = zehnder_read_test::callback_ids[1];
      check(!readcore.copy_for_serve(0, id1, sample) && !readcore.copy_for_serve(1, id0, sample),
            "cross-source stale tokens cannot serve another source");
      bus.receive_frame(response_id(bus.sent[2].can_id), {7, 0});
      check(zehnder_read_test::callback_count == 3 && zehnder_read_test::callback_indices[2] == 2,
            "third concurrent source callback");
      const auto id2 = zehnder_read_test::callback_ids[2];
      check(id2 != id0 && id2 != id1, "all per-source accepted identities distinct");
      readcore.loop();
      check(bus.sent.size() == sent_after_first_legacy, "receive/serving/loop emit no TX");
    '''
    second = r'''
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      auto &readcore = *id(reader);
      check(readcore.request(0), "repeated group starts after lease cooldown");
      const auto before = bus.sent.size();
      bus.receive_frame(response_id(bus.sent.back().can_id), {0, 0});
      check(zehnder_read_test::callback_count == 4 && zehnder_read_test::callback_indices[3] == 0,
            "repeated group callback fires for the accepted source");
      const auto new_id = zehnder_read_test::callback_ids[3];
      check(new_id != zehnder_read_test::first_id, "repeated group gets a new accepted commit identity");
      ZehnderComfoAirRead::Sample sample;
      check(!readcore.copy_for_serve(0, zehnder_read_test::first_id, sample) &&
            readcore.copy_for_serve(0, new_id, sample) &&
            sample.value.raw == 0, "old event id is stale and zero is a valid present value");
      check(bus.sent.size() == before, "no unintended TX from repeated read/callback");
      check(readcore.request(0), "explicit read starts for remote error origin check");
      const auto error_reply = response_id(bus.sent.back().can_id) | (1u << 15);
      const auto sent_before_error = bus.sent.size();
      bus.receive_frame(error_reply, {0x1f});
      RmiOutcome error_outcome;
      check(readcore.copy_outcome(0, error_outcome) &&
            error_outcome.status == RmiOutcomeStatus::ERROR &&
            error_outcome.origin == RmiOutcomeOrigin::REMOTE &&
            error_outcome.local_cause == RmiLocalCause::NONE &&
            error_outcome.remote_error_known &&
            error_outcome.remote_error == RmiWireError::PERMISSION_DENIED &&
            error_outcome.remote_error_code == 0x1f,
            "real host preserves remote error origin and raw wire code");
      check(zehnder_read_test::callback_count == 4 &&
            readcore.copy_reported(0, sample) && sample.value.raw == 0 && sample.commit_id == new_id,
            "remote error produces no accepted-source callback or state overwrite");
      check(bus.sent.size() == sent_before_error, "error outcome emits no unintended TX");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    '''
    config["esphome"]["on_boot"] = [
        {"priority": -100, "then": [{"lambda": first}, {"delay": "1100ms"}, {"lambda": second}]}
    ]
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    generated = (BUILD / name / "src/main.cpp").read_text()
    assert "if (!comfoair->configure_frame_listeners(2)) comfoair->mark_failed();" in generated
    run(name + "-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


def check_listener_count_helper():
    """Check enabled/empty/all-disabled/no-read/malformed listener-count cases."""
    from esphome import config_validation as cv  # noqa: F401  (loads ESPHome environment)
    import importlib.util
    import sys
    q_path = ROOT / "components/zehnder_comfoair_q/__init__.py"
    spec = importlib.util.spec_from_file_location("q_listener_count_check", q_path)
    if spec is None or spec.loader is None:
        raise RuntimeError("could not load q component")
    component = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = component
    spec.loader.exec_module(component)
    count = component._read_listener_count
    assert count({}) == 0
    assert count({"zehnder_comfoair_read": {"groups": []}}) == 0
    assert count({"zehnder_comfoair_read": {"groups": [{"enabled": False}]}}) == 0
    assert count({"zehnder_comfoair_read": {"groups": [{"enabled": False}, {"peer": 1}]}}) == 1
    assert count({"zehnder_comfoair_read": {"groups": [{"peer": 1, "enabled": True}]}}) == 1
    assert count({"zehnder_comfoair_read": {"groups": [None, {"enabled": False}, "x"]}}) == 0
    assert count({"zehnder_comfoair_read": {"groups": "not-a-list"}}) == 0
    assert count({"zehnder_comfoair_read": "not-a-dict"}) == 0
    assert count({"zehnder_comfoair_read": None}) == 0
    assert count("not-a-dict") == 0
    print("read listener count no-read/empty/all-disabled/enabled/malformed checks PASS (not assertion-counted)", flush=True)


def served():
    name = f"read-{MODE}-served"
    config = {
        "esphome": {"name": name, "build_path": str(BUILD / name), "build_flags": FLAGS,
                    "includes": [str(ROOT / "tests/read_test_helpers.h")]},
        "host": {}, "logger": {"level": "DEBUG"},
        "external_components": [{"source": {"type": "local", "path": str(ROOT / "components")}},
                                {"source": {"type": "local", "path": str(ROOT / "tests/components")}}],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {"id": "comfoair", "canbus_id": "test_bus"},
    }
    # Read the actual opt-in package, not a second hand-written expected binding.
    package = yaml.safe_load((ROOT / "packages/reported-settings.yml").read_text())
    config.update(package)
    config["sensor"][0]["filters"] = [{"multiply": 2.0}]
    first = r'''
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      check(id(test_bus).sent.empty(), "actual reported package has no default polling TX");
      check(id(reported_settings).request(0), "actual opt-in package GET");
      id(test_bus).receive_frame(response_id(id(test_bus).sent.back().can_id), {0xfe, 0xff});
      check(id(filter_lifetime_reported).state == 131068, "real entity optional processing receives stored reported value");
      ZehnderComfoAirRead::Sample snapshot;
      check(id(reported_settings).copy_reported(0, snapshot) && snapshot.encoded[0] == 0xfe && snapshot.encoded[1] == 0xff,
            "entity filter leaves exact reported source untouched");
      check(id(reported_settings).request(1), "actual opt-in package temperature GET");
      id(test_bus).receive_frame(response_id(id(test_bus).sent.back().can_id), {2});
      check(id(temperature_passive_reported).state == 2,
            "actual optional separately requested setting serving binding");
      check(id(reported_settings).request(2), "actual opt-in package filter range descriptor GET");
      id(test_bus).receive_frame(response_id(id(test_bus).sent.back().can_id), {99, 0, 0, 0, 100, 0, 1, 0});
      ZehnderComfoAirRead::Descriptor range_descriptor;
      check(id(reported_settings).copy_descriptor(2, range_descriptor) && range_descriptor.actual.raw == 99 &&
            range_descriptor.maximum.raw == 100 && range_descriptor.step.raw == 1,
            "actual opt-in package descriptor result is separate from ACTUAL state");
      check(id(reported_settings).request(3), "actual opt-in package filter step descriptor GET");
      id(test_bus).receive_frame(response_id(id(test_bus).sent.back().can_id), {10, 0, 0, 0, 20, 0, 2, 0});
      check(id(test_bus).sent.size() == 4, "publication and filters do not feed commands back");
    '''
    delayed = r'''
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      check(id(reported_settings).request(0), "new explicit read after lease cooldown");
      id(test_bus).receive_frame(response_id(id(test_bus).sent.back().can_id), {1,0});
      ZehnderComfoAirRead::Sample sample;
      check(!id(reported_settings).copy_for_serve(0, 1, sample), "delayed old event cannot serve a newer sample");
      check(!serve_reported_numeric(id(reported_settings), 0, 1, id(filter_lifetime_reported)),
            "stale serving event does not republish last-good state");
      check(id(filter_lifetime_reported).state == 2 && id(reported_settings).copy_reported(0, sample) && sample.encoded[0] == 1,
            "latest exact sample and processed output stay distinct after delayed work");
      check(id(test_bus).sent.size() == 5, "delayed serving emits no TX");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    '''
    config["esphome"]["on_boot"] = [{"priority": -100, "then": [{"lambda": first}, {"delay": "1100ms"}, {"lambda": delayed}]}]
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    run(name + "-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


served()
if MODE == "normal":
    check_listener_count_helper()
    callbacks()
