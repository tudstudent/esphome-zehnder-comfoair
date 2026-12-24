"""Entity-free typed shared Q/unit03/op80 ERROR bitmap coverage.

The common owner, read executor, one 32-byte/four-UINT64 decoder, canonical
reported-result store and copy/outcome API are real; only the physical bus is a
test double. This is backend/API coverage, not a product package.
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
BUILD = ROOT / "tests/.esphome" / f"error-bitmap-{MODE}"
FLAGS = {
    "normal": [],
    "asan": ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"],
    "bounds": ["-fsanitize=bounds", "-fno-sanitize-recover=all",
               "-D_GLIBCXX_ASSERTIONS"],
}[MODE]

PAIR_GROUPS = [
    {"peer": 1, "profile": "comfoair", "operation": "error_bitmap",
     "cache": True, "expose": False},
    {"peer": 2, "profile": "comfoair", "operation": "error_bitmap",
     "cache": False, "expose": False},
]
PAIR_CAPACITIES = {
    "selection": 2, "group": 2, "session": 2, "destination": 2,
    "reply": 32, "cache": 0, "sample": 0, "descriptor": 0,
    "descriptor_bytes": 0, "value": 4, "batch": 0, "text": 0,
    "request": 3, "wire_group": 0, "bitmap": 1, "bitmap_bytes": 32, "timer_evaluation": 0, "timer_evaluation_bytes": 0, "log": 0, "log_bytes": 0,
}
EXPOSE_GROUP = {"peer": 1, "profile": "comfoair", "operation": "error_bitmap",
                "cache": True, "expose": True}
RAW_GROUP = {"peer": 1, "profile": "comfoair", "operation": "error_bitmap",
             "cache": True, "expose": False}
EXPOSE_CAPACITIES = dict(PAIR_CAPACITIES, selection=1, group=1, session=1,
                         destination=1)
RAW_CAPACITIES = dict(EXPOSE_CAPACITIES)

checks = 0


def check(condition, message=""):
    global checks
    checks += 1
    if not condition:
        raise AssertionError(message or "check failed")


def command(label, argv, timeout=600):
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


def expect_rejection(label, groups, concurrency, needle):
    path = base_config(label, groups, concurrency, "std::exit(0);", include_checks=False)
    BUILD.mkdir(parents=True, exist_ok=True)
    original = label
    attempt = 1
    while (BUILD / f"{label}.log").exists():
        attempt += 1
        label = f"{original}-attempt{attempt}"
    result = subprocess.run([sys.executable, "-B", "-m", "esphome", "config", str(path)],
                            text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, timeout=300)
    (BUILD / f"{label}.log").write_text(result.stdout)
    with (BUILD / "exits.jsonl").open("a") as stream:
        stream.write(json.dumps({"label": label, "exit": result.returncode,
                                 "expected": f"rejection containing {needle!r}"}) + "\n")
    print(f"{label}: exit {result.returncode} (expected rejection)", flush=True)
    check(result.returncode != 0, f"{label}: config must be rejected")
    check(needle in result.stdout, f"{label}: expected diagnostic")


def compiler():
    spec = importlib.util.spec_from_file_location(
        "error_bitmap_codegen",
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
    pair = module.compile_reads(PAIR_GROUPS, 2)
    check(pair["capacities"] == PAIR_CAPACITIES,
          f"canonical two-peer bitmap capacities: {pair['capacities']}")
    check([item["kind"] for item in pair["selections"]] == ["error_bitmap", "error_bitmap"],
          "both selections are genuine error_bitmap targets")
    check(pair["selections"][0] == {"kind": "error_bitmap", "peer": 1,
                                    "profile": "comfoair", "operation": "error_bitmap",
                                    "cache": True, "expose": False},
          "cached peer1 selection shape")
    check(pair["selections"][1]["peer"] == 2 and pair["selections"][1]["cache"] is False,
          "uncached peer2 selection shape")
    check(pair["groups"] == [
        {"peer": 1, "first": 0, "count": 1, "multi_get": False},
        {"peer": 2, "first": 1, "count": 1, "multi_get": False},
    ], "one single-member group per explicit bitmap peer")
    check(pair["capacities"]["bitmap"] == 1 and pair["capacities"]["bitmap_bytes"] == 32,
          "only the cached peer allocates one 32-byte result slot")
    check(pair["capacities"]["reply"] == 32 and pair["capacities"]["value"] == 4 and
          pair["capacities"]["request"] == 3,
          "execution still derives 32-byte/four-word/three-byte capacity")

    expose = module.compile_reads([EXPOSE_GROUP], 1)
    check(expose["capacities"] == EXPOSE_CAPACITIES,
          f"canonical exposed bitmap capacities: {expose['capacities']}")
    raw = module.compile_reads([RAW_GROUP], 1)
    check(raw["capacities"] == RAW_CAPACITIES,
          f"canonical cached-unexposed capacities: {raw['capacities']}")
    zero = module.compile_reads([], 0)
    check(zero["capacities"] == {
        "selection": 0, "group": 0, "session": 0, "destination": 0, "reply": 0,
        "cache": 0, "sample": 0, "descriptor": 0, "descriptor_bytes": 0,
        "value": 0, "batch": 0, "text": 0, "request": 0, "wire_group": 0,
        "bitmap": 0, "bitmap_bytes": 0, "timer_evaluation": 0, "timer_evaluation_bytes": 0, "log": 0, "log_bytes": 0,
    }, f"zero-selected capacities: {zero['capacities']}")

    composition = module.compile_reads(package_groups() + [EXPOSE_GROUP], 2)
    capacities = composition["capacities"]
    check(capacities["selection"] == 11 and capacities["group"] == 11 and
          capacities["cache"] == 8 and capacities["descriptor"] == 2 and
          capacities["sample"] == 4 and capacities["reply"] == 32 and
          capacities["value"] == 4 and capacities["request"] == 5 and
          capacities["bitmap"] == 1 and capacities["bitmap_bytes"] == 32,
          f"existing settings/VERSION composition preserved: {capacities}")

    catalogue = json.loads((ROOT / "components/zehnder_comfoair_read/read_definitions.json").read_text())
    operation = catalogue["operations"]["error_bitmap"]
    check(operation["key"] == "Q/unit03/op80/bitmap256" and operation["unit"] == 3 and
          operation["subunit"] == 1 and operation["opcode"] == 0x80 and
          operation["request_bytes"] == 3 and operation["reply_bytes"] == 32 and
          operation["words"] == 4 and operation["word_type"] == "uint64" and
          operation["clearing"] is False and operation["send_authorized"] is True,
          "canonical op80 facts are declared once")
    check(operation["callers"] == ["client:unit03-sync-getactiveerrors",
                                   "client:unit03-getactiveerrors-direct"],
          "both caller labels link the one operation")
    linked = {row["key"]: row for row in catalogue["read_constructors"]}
    for key in operation["callers"]:
        row = linked[key]
        check(row["shared_operation"] == operation["key"] and
              row["send_authorized"] is True and
              row["safety"] == "proven-read-nonmutating" and
              row["wire_request"]["bytes"] == [128, 3, 1] and
              row["reply"]["bytes"] == 32 and row["reply"]["words"] == 4,
              f"{key}: established facts and link, no false unresolved state")

    # Config-contract failures: duplicate peers, expose without cache, property
    # fields, unit overrides, unknown/clear operations and peer bounds.
    cases = [
        ([PAIR_GROUPS[0], dict(PAIR_GROUPS[0], cache=False)], 2,
         "duplicate selected error_bitmap peer"),
        ([{"peer": 1, "profile": "comfoair", "operation": "error_bitmap",
           "cache": False, "expose": True}], 1, "expose requires cache"),
        ([{"peer": 1, "profile": "comfoair", "operation": "error_bitmap",
           "properties": []}], 1, "invalid error_bitmap read group"),
        ([{"peer": 1, "profile": "comfoair", "operation": "error_bitmap",
           "unit": 3}], 1, "invalid error_bitmap read group"),
        ([{"peer": 1, "operation": "error_bitmap"}], 1,
         "requires the explicit comfoair profile"),
        ([{"peer": 1, "profile": "other", "operation": "error_bitmap"}], 1,
         "requires the explicit comfoair profile"),
        ([{"peer": 1, "profile": "comfoair", "operation": "clear"}], 1,
         "invalid read group"),
        ([{"peer": 0, "profile": "comfoair", "operation": "error_bitmap"}], 1,
         "explicit peer 1..63"),
        ([{"peer": 64, "profile": "comfoair", "operation": "error_bitmap"}], 1,
         "explicit peer 1..63"),
    ]
    for groups, concurrency, needle in cases:
        try:
            module.compile_reads(groups, concurrency)
        except ValueError as error:
            check(needle in str(error), f"rejection {needle!r}: {error}")
        else:
            raise AssertionError(f"invalid bitmap configuration admitted: {groups}")

    component = (ROOT / "components/zehnder_comfoair_read/zehnder_comfoair_read.h").read_text()
    store = (ROOT / "components/zehnder_comfoair_read/reported_store.h").read_text()
    check(component.index("read_group_valid(selection.data()") <
          component.index("results_.configure(selection.data()"),
          "reader validates every group before configuring/publishing partitions")
    check(component.index("results_.configure(selection.data()") <
          component.index("selections_[i] = selection[i];"),
          "reader publishes selections only after canonical store configuration")
    check(store.index("property_.validate(") < store.index("property_.configure(") and
          store.index("descriptor_.validate(") < store.index("descriptor_.configure(") and
          store.index("bitmap_.validate(") < store.index("bitmap_.configure("),
          "canonical store prevalidates all partitions before publishing any")
    check("if (first.cache && bitmap_committed)" in component,
          "cached bitmap raw notification is independent of expose")


def pure_store():
    binary = BUILD / "error_bitmap_store_checks"
    command("pure-store-compile", [
        "g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", *FLAGS,
        "-DZEHNDER_RMI_TEXT_CAPACITY=32", "-DZEHNDER_RMI_BATCH_CAPACITY=2",
        "-DZEHNDER_RMI_WIRE_GROUP_CAPACITY=2", "-DZEHNDER_RMI_VALUE_CAPACITY=4",
        "-DZEHNDER_RMI_REQUEST_CAPACITY=32",
        "-I", ROOT, ROOT / "tests/error_bitmap_store_checks.cpp", "-o", binary,
    ])
    command("pure-store-run", [binary])
    wire = BUILD / "error_bitmap_wire_checks"
    command("pure-wire-compile", [
        "g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", *FLAGS,
        "-DZEHNDER_RMI_TEXT_CAPACITY=0", "-DZEHNDER_RMI_BATCH_CAPACITY=1",
        "-DZEHNDER_RMI_WIRE_GROUP_CAPACITY=1", "-DZEHNDER_RMI_VALUE_CAPACITY=4",
        "-DZEHNDER_RMI_REQUEST_CAPACITY=3",
        "-I", ROOT, ROOT / "tests/error_bitmap_wire_checks.cpp", "-o", wire,
    ])
    command("pure-wire-run", [wire])


def base_config(name, groups, concurrency, code, include_checks=True,
                owner=True, on_reported=None, actions=None, read_id="q_errors",
                globals_config=None):
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "build_flags": FLAGS,
            "on_boot": [{"priority": -100, "then": actions if actions is not None
                         else [{"lambda": code}]}],
        },
        "host": {}, "logger": {"level": "DEBUG"},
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
    if include_checks:
        config["esphome"]["includes"] = [str(ROOT / "tests/error_bitmap_checks.h")]
    read = {"id": read_id, "concurrency": concurrency, "groups": groups}
    if owner:
        config["zehnder_comfoair_rmi"] = {"id": "q_rmi", "zehnder_id": "comfoair"}
        read["rmi_id"] = "q_rmi"
    if on_reported:
        read["on_reported"] = on_reported
    config["zehnder_comfoair_read"] = read
    if globals_config:
        config["globals"] = globals_config
    path = BUILD / f"{name}.yaml"
    BUILD.mkdir(parents=True, exist_ok=True)
    path.write_text(yaml.safe_dump(config, sort_keys=False, width=100000))
    return path


def generated(name, plan, composition=False, zero=False, callback=0):
    defines = (BUILD / name / "src/esphome/core/defines.h").read_text()
    capacities = plan["capacities"]
    expected = {
        "ZEHNDER_READ_SELECTION_CAPACITY": capacities["selection"],
        "ZEHNDER_READ_GROUP_CAPACITY": capacities["group"],
        "ZEHNDER_READ_CACHE_CAPACITY": capacities["cache"],
        "ZEHNDER_READ_SAMPLE_CAPACITY": capacities["sample"],
        "ZEHNDER_READ_DESCRIPTOR_CAPACITY": capacities["descriptor"],
        "ZEHNDER_READ_DESCRIPTOR_BYTES_CAPACITY": capacities["descriptor_bytes"],
        "ZEHNDER_READ_BITMAP_CAPACITY": capacities["bitmap"],
        "ZEHNDER_READ_BITMAP_BYTES_CAPACITY": capacities["bitmap_bytes"],
        "ZEHNDER_READ_CALLBACK_CAPACITY": callback,
    }
    if not zero:
        expected.update({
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
        })
    for key, value in expected.items():
        check(f"{key} {value}" in defines, f"{name}: generated {key} == {value}")
    check("USE_SENSOR" not in defines and "USE_TEXT_SENSOR" not in defines,
          f"{name}: bitmap backend generates no entities")
    main = (BUILD / name / "src/main.cpp").read_text()
    code = "\n".join(line for line in main.splitlines()
                     if not line.lstrip().startswith("//"))
    if not composition and not zero:
        for item in plan["selections"]:
            needle = "for_error_bitmap(%d,%s,%s)" % (
                item["peer"], str(item["cache"]).lower(), str(item["expose"]).lower())
            check(code.count(needle) == 1, f"{name}: tagged {needle}")
    if zero:
        check("ReadSelection::for_error_bitmap(" not in code,
              "zero selected generates no bitmap target")
    return code


def run_pair():
    plan = compiler().compile_reads(PAIR_GROUPS, 2)
    code = r'''
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto *reader = id(q_errors);
ZehnderComfoAirRead::Bitmap sample;
RmiOutcome outcome;
check(!reader->copy_error_bitmap({1}, sample) && !reader->copy_error_bitmap({2}, sample),
      "both bitmap peers are absent before any request");
check(!reader->copy_error_bitmap_outcome({1}, outcome) &&
      !reader->copy_error_bitmap_outcome({2}, outcome),
      "no invented outcomes before any request");
check(bus.sent.empty() && bus.requests.empty(),
      "bitmap-only setup has no unsolicited boot traffic");

const uint32_t first_response =
    error_bitmap_test::request(reader, bus, {1}, "explicit cached peer1 request");
const uint32_t second_response =
    error_bitmap_test::request(reader, bus, {2}, "explicit uncached peer2 request");
const auto two_peer_sent = bus.sent.size();

uint32_t before = esphome::millis();
error_bitmap_test::reply(bus, first_response, error_bitmap_test::payload());
uint32_t after = esphome::millis();
check(reader->copy_error_bitmap({1}, sample), "cached peer1 result is stored");
error_bitmap_test::check_sample(sample, 1, first_response | (1u << 14), before, after,
                                "cached peer1 exact source/time/can/commit sample");
ZehnderComfoAirRead::Bitmap mutable_copy;
check(reader->copy_error_bitmap({1}, mutable_copy), "independent bitmap copy");
mutable_copy.words[0].raw = 0;
mutable_copy.encoded[0] = 0;
mutable_copy.target.peer = 9;
mutable_copy.present = false;
ZehnderComfoAirRead::Bitmap again;
check(reader->copy_error_bitmap({1}, again) &&
      again.words[0].raw == error_bitmap_test::expected_word(0) &&
      again.encoded[0] == 1 && again.target.peer == 1 && again.present,
      "mutating a copied bitmap cannot alter the stored sample");
check(!reader->copy_error_bitmap({2}, sample), "uncached peer2 has no persistent sample");
check(!reader->copy_error_bitmap_outcome({2}, outcome), "peer2 outcome is not peer1's");
check(reader->copy_error_bitmap_outcome({1}, outcome) &&
      outcome.status == RmiOutcomeStatus::OK,
      "one whole cached peer outcome is OK");

before = esphome::millis();
error_bitmap_test::reply(bus, second_response, error_bitmap_test::payload());
after = esphome::millis();
check(reader->copy_error_bitmap_outcome({2}, outcome) &&
      outcome.status == RmiOutcomeStatus::OK,
      "uncached peer2 completes through the shared engine with a truthful outcome");
check(!reader->copy_error_bitmap({2}, sample), "uncached copy remains unavailable");
check(reader->copy_error_bitmap({1}, sample) && sample.commit_id != 0,
      "peer1 sample survives peer2 completion");
ZehnderComfoAirRead::Bitmap committed;
check(reader->copy_error_bitmap({1}, sample.commit_id, committed) &&
      committed.commit_id == sample.commit_id &&
      committed.words[0].raw == error_bitmap_test::expected_word(0),
      "commit overload returns only the accepted cached result");
check(!reader->copy_error_bitmap({1}, sample.commit_id + 1, committed),
      "wrong commit cannot serve a bitmap result");
check(reader->copy_outcome(ReadTarget::for_error_bitmap(1), outcome) &&
      outcome.status == RmiOutcomeStatus::OK,
      "tagged outcome accessor addresses the bitmap peer");

const auto sent_before_separation = bus.sent.size();
check(!reader->request(0), "property group-index overload rejects the bitmap group");
check(!reader->request({1, 3, 1, 0}, RmiGetType::ACTUAL),
      "a property0 sentinel cannot request the bitmap");
check(!reader->request(ReadTarget::for_property({1, 3, 1, 0x80}, RmiGetType::ACTUAL)),
      "an opcode-shaped property cannot request the bitmap");
ZehnderComfoAirRead::Sample property_sample;
ZehnderComfoAirRead::Descriptor descriptor;
check(!reader->copy_reported({1, 3, 1, 0}, property_sample) &&
      !reader->copy_descriptor({1, 3, 1, 0}, RmiGetType::RANGE, descriptor),
      "bitmap results never appear as property or descriptor copies");
check(!reader->copy_outcome(0, outcome),
      "property-only group outcome overload rejects the bitmap group");
check(!reader->copy_for_serve(0, sample.commit_id, property_sample),
      "property-only serve overload rejects the bitmap selection");
check(!reader->copy_error_bitmap_for_serve(0, sample.commit_id, committed),
      "expose:false cached bitmap is not serveable");
check(bus.sent.size() == sent_before_separation,
      "separation and copies add no TX or PDO request");
check(bus.requests.empty(), "no PDO/RTR request is created");
check(bus.sent.size() == two_peer_sent, "only the two explicit bitmap requests transmitted");
std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
'''
    path = base_config("pair", PAIR_GROUPS, 2, code)
    command("pair-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    generated("pair", plan)
    command("pair-execute", [BUILD / "pair/.pioenvs/pair/program"], 30)


def run_expose():
    plan = compiler().compile_reads([EXPOSE_GROUP], 1)
    callback = [{"then": [{"lambda":
        "using namespace zehnder_comfoair_q; ZehnderComfoAirRead::Bitmap served; "
        "if (id(q_errors).copy_error_bitmap_for_serve(index, commit_id, served) && "
        "served.target == zehnder_comfoair_q::ErrorBitmapTarget{1} && "
        "served.commit_id == commit_id && "
        "served.words[0].raw == error_bitmap_test::expected_word(0)) "
        "{ id(bitmap_callback_seen) = true; }"}]}]
    code = r'''
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto *reader = id(q_errors);
const uint32_t response = error_bitmap_test::request(reader, bus, {1},
                                                     "explicit exposed bitmap request");
const auto before = esphome::millis();
error_bitmap_test::reply(bus, response, error_bitmap_test::payload());
const auto after = esphome::millis();
ZehnderComfoAirRead::Bitmap sample;
check(reader->copy_error_bitmap({1}, sample), "exposed cached bitmap stored");
error_bitmap_test::check_sample(sample, 1, response | (1u << 14), before, after,
                                "exposed cached exact sample");
check(id(bitmap_callback_seen), "expose callback observed the commit via serve");
ZehnderComfoAirRead::Bitmap served;
check(reader->copy_error_bitmap_for_serve(0, sample.commit_id, served) &&
      served.commit_id == sample.commit_id,
      "exposed result is serveable by selection index/commit");
check(!reader->copy_error_bitmap_for_serve(0, sample.commit_id + 1, served),
      "stale commit cannot serve");
check(!reader->copy_error_bitmap_for_serve(1, sample.commit_id, served),
      "out-of-range selection cannot serve");
check(bus.sent.size() == 1 && bus.requests.empty(),
      "expose/serve adds no further TX or PDO request");
std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
'''
    path = base_config("expose", [EXPOSE_GROUP], 1, code, on_reported=callback)
    text = path.read_text() + "globals:\n  - id: bitmap_callback_seen\n    type: bool\n    restore_value: false\n    initial_value: 'false'\n"
    path.write_text(text)
    command("expose-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    generated("expose", plan, callback=1)
    command("expose-execute", [BUILD / "expose/.pioenvs/expose/program"], 30)


def run_raw_boundaries():
    plan = compiler().compile_reads([RAW_GROUP], 1)
    callback = [{"then": [{"lambda":
        "using namespace zehnder_comfoair_q; ZehnderComfoAirRead::Bitmap inside; "
        "if (id(q_errors).copy_error_bitmap({1}, inside) && inside.present) "
        "{ id(bitmap_notify_copy_ok) = true; } "
        "id(bitmap_notify_count) += 1;"}]}]
    globals_config = [
        {"id": "bitmap_notify_count", "type": "int", "restore_value": False,
         "initial_value": "0"},
        {"id": "bitmap_notify_copy_ok", "type": "bool", "restore_value": False,
         "initial_value": "false"},
    ]
    code = r'''
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto *reader = id(q_errors);
ZehnderComfoAirRead::Bitmap sample;
RmiOutcome outcome;
check(!reader->copy_error_bitmap({1}, sample) &&
      !reader->copy_error_bitmap_outcome({1}, outcome) &&
      id(bitmap_notify_count) == 0 && !id(bitmap_notify_copy_ok),
      "cached raw peer is absent before any request");
check(bus.sent.empty() && bus.requests.empty(),
      "raw bitmap consumer setup emits no unsolicited traffic");

const auto high_bytes = error_bitmap_test::high_bit_payload();
const auto high_words = error_bitmap_test::high_bit_words();
uint32_t response = error_bitmap_test::request(reader, bus, {1},
                                               "explicit high-bit bitmap request");
auto before = esphome::millis();
error_bitmap_test::reply(bus, response, high_bytes);
auto after = esphome::millis();
check(reader->copy_error_bitmap({1}, sample), "cached unexposed high-bit sample is stored");
error_bitmap_test::check_custom_sample(sample, 1, response | (1u << 14), before, after,
                                       high_bytes, high_words,
                                       "exact bit63/UINT64_MAX high-bit sample");
check(id(bitmap_notify_count) == 1 && id(bitmap_notify_copy_ok),
      "one raw notification for cached unexposed result and reentrant copy is visible");
ZehnderComfoAirRead::Bitmap served;
check(!reader->copy_error_bitmap_for_serve(0, sample.commit_id, served),
      "raw copy notification does not enable exposed serving");

const std::array<uint8_t, 32> zero_bytes{};
const auto zero_words = error_bitmap_test::zero_words();
response = error_bitmap_test::request(reader, bus, {1}, "explicit all-zero bitmap request");
before = esphome::millis();
error_bitmap_test::reply(bus, response, zero_bytes);
after = esphome::millis();
ZehnderComfoAirRead::Bitmap zero_sample;
check(reader->copy_error_bitmap({1}, zero_sample), "present all-zero sample is copied");
error_bitmap_test::check_custom_sample(zero_sample, 1, response | (1u << 14), before, after,
                                       zero_bytes, zero_words,
                                       "present all-zero sample distinct from absence");
check(zero_sample.present && zero_sample.words[3].raw == 0 &&
      zero_sample.encoded[0] == 0 && zero_sample.encoded[31] == 0,
      "all-zero words and all 32 bytes are retained");
check(id(bitmap_notify_count) == 2, "second committed cached bitmap notifies exactly once");
const uint64_t prior_commit = zero_sample.commit_id;

response = error_bitmap_test::request(reader, bus, {1}, "explicit bitmap request before remote error");
error_bitmap_test::reply_error(bus, response, 0x0E);
check(reader->copy_error_bitmap_outcome({1}, outcome) &&
      outcome.status == RmiOutcomeStatus::ERROR &&
      outcome.origin == RmiOutcomeOrigin::REMOTE &&
      outcome.error == RmiError::UNKNOWN_PROPERTY,
      "ordinary remote error is typed REMOTE without a commit");
check(id(bitmap_notify_count) == 2, "remote error adds no raw notification");
check(reader->copy_error_bitmap({1}, sample) && sample.commit_id == prior_commit &&
      sample.words[3].raw == 0 && sample.encoded[0] == 0,
      "remote error does not overwrite the prior present sample");
check(bus.sent.size() == 3 && bus.requests.empty(),
      "only three explicit requests transmit; no PDO/RTR or SET");
std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
'''
    path = base_config("raw", [RAW_GROUP], 1, code, on_reported=callback,
                       globals_config=globals_config)
    command("raw-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    generated("raw", plan, callback=1)
    command("raw-execute", [BUILD / "raw/.pioenvs/raw/program"], 30)


def run_timeout_cancel():
    plan = compiler().compile_reads([EXPOSE_GROUP], 1)
    first = r'''
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto *reader = id(q_errors);
error_bitmap_test::request(reader, bus, {1}, "explicit bitmap request before timeout");
const auto sent = bus.sent.size();
check(!reader->request_error_bitmap({1}), "active bitmap request is not duplicated");
check(bus.sent.size() == sent, "duplicate active request adds no traffic");
check(bus.requests.empty(), "timeout setup sends no PDO/RTR request");
'''
    second = r'''
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto *reader = id(q_errors);
RmiOutcome outcome;
ZehnderComfoAirRead::Bitmap sample;
check(reader->copy_error_bitmap_outcome({1}, outcome) &&
      outcome.status == RmiOutcomeStatus::TIMEOUT,
      "no reply yields the ordinary shared timeout outcome");
check(!reader->copy_error_bitmap({1}, sample), "timeout commits no bitmap sample");
const auto before = bus.sent.size();
check(reader->request_error_bitmap({1}), "explicit request after timeout");
check(bus.sent.size() == before + 1, "second bitmap request frame");
check(reader->cancel(0), "bitmap group can be cancelled by its explicit group index");
check(reader->copy_error_bitmap_outcome({1}, outcome) &&
      outcome.status == RmiOutcomeStatus::CANCELLED,
      "cancel yields the ordinary shared CANCELLED outcome");
check(!reader->copy_error_bitmap({1}, sample), "cancel commits no bitmap sample");
std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
'''
    path = base_config("timeout", [EXPOSE_GROUP], 1, first,
                       actions=[{"lambda": first}, {"delay": "1100ms"},
                                {"lambda": second}])
    command("timeout-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    command("timeout-execute", [BUILD / "timeout/.pioenvs/timeout/program"], 30)


def run_zero():
    plan = compiler().compile_reads([], 0)
    code = r'''
using namespace zehnder_comfoair_q;
using esphome::test_canbus::check;
auto &bus = *id(test_bus);
auto *reader = id(zero_errors);
RmiOutcome outcome;
ZehnderComfoAirRead::Bitmap sample;
check(!reader->request_error_bitmap({1}) &&
      !reader->request(ReadTarget::for_error_bitmap(2)) &&
      !reader->request_selection(0) &&
      !reader->copy_error_bitmap({1}, sample) &&
      !reader->copy_error_bitmap_outcome({1}, outcome),
      "zero-selected bitmap APIs return false without a slot");
check(bus.sent.empty() && bus.requests.empty(),
      "zero selected emits no TX or PDO request");
std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
'''
    path = base_config("zero", [], 0, code, owner=False, read_id="zero_errors")
    command("zero-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    generated("zero", plan, zero=True)
    command("zero-execute", [BUILD / "zero/.pioenvs/zero/program"], 30)


def config_denials():
    expect_rejection("reject-duplicate", [PAIR_GROUPS[0], dict(PAIR_GROUPS[0])], 2,
                     "duplicate selected error_bitmap peer")
    expect_rejection("reject-expose", [{"peer": 1, "profile": "comfoair",
                                        "operation": "error_bitmap", "expose": True}], 1,
                     "expose requires cache")
    expect_rejection("reject-unit", [{"peer": 1, "profile": "comfoair",
                                      "operation": "error_bitmap", "unit": 3}], 1,
                     "invalid error_bitmap read group")
    expect_rejection("reject-clear", [{"peer": 1, "profile": "comfoair",
                                       "operation": "clear"}], 1, "invalid read group")


def main():
    plan_checks()
    pure_store()
    run_pair()
    run_expose()
    run_raw_boundaries()
    run_timeout_cancel()
    run_zero()
    if MODE == "normal":
        config_denials()
    summary = f"PASS: {checks} typed error bitmap checks ({MODE})\n"
    (BUILD / "summary.txt").write_text(summary)
    print(summary, end="")


if __name__ == "__main__":
    main()
