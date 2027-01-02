"""Fresh pure and actual entity-free ESPHome host tests of the read component."""

from __future__ import annotations

import hashlib
import importlib.util
import json
import os
import subprocess
import sys
from collections.abc import Sequence
from pathlib import Path
from typing import NotRequired, TypedDict

import yaml

ROOT = Path(__file__).resolve().parents[1]
MODE = os.environ.get("SCOPE_TEST_MODE", "normal")
BUILD = ROOT / "tests/.esphome" / f"rmi-read-{MODE}"
BUILD.mkdir(parents=True, exist_ok=True)
FLAGS = {
    "normal": [],
    "asan": ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"],
    "bounds": ["-fsanitize=bounds", "-fno-sanitize-recover=all", "-D_GLIBCXX_ASSERTIONS"],
}[MODE]


def run(label: str, argv: Sequence[object], timeout: int = 600) -> None:
    """Run one bounded command and retain its log and exit record."""
    result = subprocess.run(
        [str(x) for x in argv], check=False, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout
    )
    (BUILD / (label + ".log")).write_bytes(result.stdout)
    with (BUILD / "exits.jsonl").open("a") as stream:
        stream.write(json.dumps({"label": label, "argv": [str(x) for x in argv], "exit": result.returncode}) + "\n")
    print(label, result.returncode, flush=True)
    if result.returncode:
        print(result.stdout.decode(errors="replace")[-12000:])
        raise SystemExit(result.returncode)


def clock_lifecycle_host() -> None:
    """Real host: transfer failure and cancel terminal clocks anchor cooldown."""
    name = f"read-{MODE}-clock-lifecycle"
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "build_flags": FLAGS,
            "includes": [str(ROOT / "tests/read_test_helpers.h"), str(ROOT / "tests/read_callback_checks.h")],
        },
        "host": {},
        "logger": {"level": "DEBUG"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [{"platform": "test_read_clock_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {"id": "comfoair", "canbus_id": "test_bus"},
        "zehnder_comfoair_read": {
            "id": "reader",
            "zehnder_id": "comfoair",
            "concurrency": 1,
            "groups": [
                {
                    "peer": 1,
                    "properties": [
                        {
                            "profile": "comfoair",
                            "unit": 0x1C,
                            "subunit": 1,
                            "property": 3,
                            "cache": True,
                            "expose": True,
                        }
                    ],
                }
            ],
            "on_reported": [{"then": [{"lambda": "zehnder_read_test::record_callback(index, commit_id);"}]}],
        },
    }
    lambda_code = r"""
      using namespace zehnder_comfoair_q;
      using esphome::test_read_clock_canbus::check;
      auto &bus = *id(test_bus);
      auto &readcore = *id(reader);
      auto &parent = *id(comfoair);
      auto wait_until_ms = [](uint32_t target) {
        while (static_cast<int32_t>(target - esphome::millis()) > 0)
          std::this_thread::sleep_for(std::chrono::milliseconds(5));
      };
      auto sequence_of = [](const esphome::canbus::CanFrame &frame) -> uint32_t {
        return (frame.can_id >> 17) & 3u;
      };
      check(bus.sent.empty() && bus.requests.empty() && bus.attempted.empty(),
            "clock lifecycle config has no startup TX");
      // Stage A: real component transport failure preserves the terminal clock.
      bus.fail_next_send = 1;
      bus.send_delay_ms = 400;
      const uint32_t request_start = esphome::millis();
      const bool first_started = readcore.request(0);
      const uint32_t request_end = esphome::millis();
      check(!first_started, "stage A transport send failure request returns false");
      check(bus.attempted.size() == 1 && bus.sent.empty() && bus.requests.empty() &&
            sequence_of(bus.attempted[0]) == 0 &&
            bus.attempted[0].can_data_length_code == 5 &&
            bus.attempted[0].data[0] == 1 && bus.attempted[0].data[1] == 0x1c &&
            bus.attempted[0].data[2] == 1 && bus.attempted[0].data[3] == 0x10 &&
            bus.attempted[0].data[4] == 3,
            "stage A failed send attempted exactly the literal sequence0 GET frame without recording it sent");
      ZehnderComfoAirRead::Sample sample;
      check(!readcore.copy_reported(0, sample) && zehnder_read_test::callback_count == 0,
            "stage A transport failure fabricates no reported sample or callback");
      RmiOutcome failure_outcome;
      const bool failure_outcome_copied = readcore.copy_outcome(0, failure_outcome);
      const uint32_t failure_terminal =
          failure_outcome_copied ? failure_outcome.completed_ms : request_end;
      const bool failure_bounded =
          uint32_t(failure_terminal - request_start) >= 400u &&
          uint32_t(failure_terminal - request_start) <= uint32_t(request_end - request_start);
      check(failure_outcome_copied &&
            failure_outcome.status == RmiOutcomeStatus::ERROR &&
            failure_outcome.origin == RmiOutcomeOrigin::LOCAL &&
            failure_outcome.local_cause == RmiLocalCause::TRANSPORT_SEND_FAILED &&
            failure_outcome.transaction == 1 && failure_outcome.kind == RmiRequestKind::GET &&
            failure_outcome.received_ms == 0 && failure_bounded,
            "stage A outcome is local TRANSPORT_SEND_FAILED with unchanged transaction/kind and honest terminal time");
      bus.send_delay_ms = 0;
      wait_until_ms(request_start + 1150u);
      const uint32_t second_start = esphome::millis();
      check(uint32_t(second_start - request_start) > 1000u &&
            static_cast<int32_t>((failure_terminal + 1000u) - second_start) > 0,
            "stage A second read instant is after request_start+1000 and before failure_terminal+1000");
      const size_t sent_before_second = bus.sent.size();
      const bool second_started = readcore.request(0);
      check(second_started && bus.sent.size() == sent_before_second + 1,
            "stage A second public read after transport failure starts with a successful send");
      const uint32_t second_sequence =
          bus.sent.empty() ? 255u : ((bus.sent.back().can_id >> 17) & 3u);
      check(second_sequence == 1,
            "stage A second public read uses literal lane1 while lane0 cooldown from terminal failure remains active");
      const size_t sent_before_legacy = bus.sent.size();
      const bool legacy_accepted = parent.set_filter_lifetime(180);
      const bool legacy_sent = bus.sent.size() == sent_before_legacy + 1;
      const uint32_t legacy_sequence =
          bus.sent.empty() ? 255u : ((bus.sent.back().can_id >> 17) & 3u);
      check(legacy_accepted && legacy_sent &&
            bus.sent.back().can_data_length_code == 6 &&
            bus.sent.back().data[0] == 3 && bus.sent.back().data[1] == 0x1c &&
            bus.sent.back().data[2] == 1 && bus.sent.back().data[3] == 3 &&
            bus.sent.back().data[4] == 180 && bus.sent.back().data[5] == 0,
            "stage A legacy control frame stays accepted with exact payload during read cooldown");
      check(legacy_sequence == 2 && legacy_sequence != 0 && legacy_sequence != second_sequence,
            "stage A legacy control skips held lane0 and active lane1 and takes literal lane2 without collision");
      wait_until_ms(failure_terminal + 1050u);
      const uint32_t reuse_start = esphome::millis();
      check(uint32_t(reuse_start - failure_terminal) >= 1000u,
            "stage A lane0 reuse instant has crossed failure_terminal+1000 ms");
      const bool second_cancelled = readcore.cancel(0);
      RmiOutcome second_outcome;
      check(second_cancelled && readcore.copy_outcome(0, second_outcome) &&
            second_outcome.status == RmiOutcomeStatus::CANCELLED &&
            second_outcome.origin == RmiOutcomeOrigin::LOCAL &&
            second_outcome.local_cause == RmiLocalCause::CANCELLED,
            "stage A second read cancels cleanly through the public component");
      const size_t sent_before_third = bus.sent.size();
      const bool third_started = readcore.request(0);
      const uint32_t third_sequence =
          bus.sent.empty() ? 255u : ((bus.sent.back().can_id >> 17) & 3u);
      check(third_started && bus.sent.size() == sent_before_third + 1 && third_sequence == 0,
            "stage A lane0 is reusable with literal sequence0 after failure_terminal+1000");
      const bool third_cancelled = readcore.cancel(0);
      check(third_cancelled, "stage A cleanup cancels the third read");
      const uint32_t cleanup_start = esphome::millis();
      wait_until_ms(cleanup_start + 1050u);
      // Stage B: component cancel lifecycle (masked positive control on both engines).
      const size_t stage_b_sent = bus.sent.size();
      const bool stage_b_first = readcore.request(0);
      const uint32_t stage_b_first_sequence =
          bus.sent.empty() ? 255u : ((bus.sent.back().can_id >> 17) & 3u);
      check(stage_b_first && bus.sent.size() == stage_b_sent + 1 && stage_b_first_sequence == 0,
            "stage B fresh public read starts on literal lane0");
      const uint32_t cancel_before = esphome::millis();
      const bool cancel_ok = readcore.cancel(0);
      const uint32_t cancel_after = esphome::millis();
      RmiOutcome cancel_outcome;
      const bool cancel_outcome_copied = readcore.copy_outcome(0, cancel_outcome);
      const uint32_t cancel_terminal =
          cancel_outcome_copied ? cancel_outcome.completed_ms : cancel_after;
      check(cancel_ok && cancel_outcome_copied &&
            cancel_outcome.status == RmiOutcomeStatus::CANCELLED &&
            cancel_outcome.origin == RmiOutcomeOrigin::LOCAL &&
            cancel_outcome.local_cause == RmiLocalCause::CANCELLED &&
            cancel_outcome.received_ms == 0 &&
            uint32_t(cancel_terminal - cancel_before) <= uint32_t(cancel_after - cancel_before),
            "stage B component cancel outcome is CANCELLED/LOCAL/CANCELLED with actual cancel completion time");
      const size_t sent_after_cancel = bus.sent.size();
      readcore.loop();
      RmiOutcome cancel_copy;
      check(readcore.copy_outcome(0, cancel_copy) &&
            cancel_copy.completed_ms == cancel_terminal &&
            cancel_copy.status == RmiOutcomeStatus::CANCELLED &&
            bus.sent.size() == sent_after_cancel,
            "stage B repeated copy_outcome and loop retain cancel completion time and emit no TX");
      wait_until_ms(cancel_terminal + 900u);
      const uint32_t before_boundary = esphome::millis();
      check(uint32_t(before_boundary - cancel_terminal) >= 900u &&
            uint32_t(before_boundary - cancel_terminal) < 1000u,
            "stage B second read instant is after cancel+900 ms and before cancel+1000 ms");
      const size_t sent_before_second_b = bus.sent.size();
      const bool second_b_started = readcore.request(0);
      const uint32_t second_b_sequence =
          bus.sent.empty() ? 255u : ((bus.sent.back().can_id >> 17) & 3u);
      check(second_b_started && bus.sent.size() == sent_before_second_b + 1 && second_b_sequence == 1,
            "stage B public read before cancel+1000 uses literal lane1 while lane0 is still cooling");
      wait_until_ms(cancel_terminal + 1050u);
      const uint32_t after_boundary = esphome::millis();
      check(uint32_t(after_boundary - cancel_terminal) >= 1000u,
            "stage B lane0 reuse instant crosses cancel+1000 ms");
      const bool second_b_cancelled = readcore.cancel(0);
      check(second_b_cancelled, "stage B lane1 read cancels cleanly after the cooldown boundary");
      const size_t sent_before_third_b = bus.sent.size();
      const bool third_b_started = readcore.request(0);
      const uint32_t third_b_sequence =
          bus.sent.empty() ? 255u : ((bus.sent.back().can_id >> 17) & 3u);
      check(third_b_started && bus.sent.size() == sent_before_third_b + 1 && third_b_sequence == 0,
            "stage B lane0 is reusable with literal sequence0 after cancel+1000 ms");
      std::exit(esphome::test_read_clock_canbus::failures ? 1 : 0);
    """
    config["esphome"]["on_boot"] = [{"priority": -100, "then": [{"lambda": lambda_code}]}]
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    compile_commands = (BUILD / name / ".pioenvs" / name / "compile_commands.json").read_text()
    assert ("ZEHNDER_RAW_STATE_" + "TEST_ACCESS") not in compile_commands
    run(name + "-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


clock_lifecycle_host()

pure = BUILD / "pure"
run(
    "pure-compile",
    [
        "g++",
        "-std=c++17",
        "-Wall",
        "-Wextra",
        "-Werror",
        *FLAGS,
        "-DZEHNDER_READ_VALUE_CAPACITY=4",
        "-DZEHNDER_READ_BATCH_CAPACITY=2",
        "-DZEHNDER_READ_WIRE_GROUP_CAPACITY=2",
        "-DZEHNDER_READ_TEXT_CAPACITY=16",
        "-DZEHNDER_READ_REQUEST_CAPACITY=16",
        "-I",
        ROOT,
        ROOT / "tests/rmi_read_checks.cpp",
        "-o",
        pure,
    ],
)
run("pure-run", [pure])

read_component = ROOT / "components/zehnder_comfoair_read"
assert not (read_component / "read_definitions.json").exists()
assert not (read_component / "representation.h").exists()
assert not (read_component / "rmi_read.h").exists()
compiler_source = (read_component / "read_codegen.py").read_text()
assert "load_protocol_declarations" in compiler_source and "declaration_validation.py" in compiler_source

spec = importlib.util.spec_from_file_location("read_codegen", read_component / "read_codegen.py")
if spec is None or spec.loader is None:
    raise RuntimeError("could not load read_codegen.py")
compiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compiler)
groups = [
    {"peer": 1, "properties": [{"profile": "comfoair", "unit": 28, "subunit": 1, "property": 3, "cache": True}]},
    {"peer": 1, "properties": [{"profile": "comfoair", "unit": 29, "subunit": 1, "property": 4, "cache": True}]},
]
plan = compiler.compile_reads(groups, 1)
assert plan["capacities"] == {
    "selection": 2,
    "group": 2,
    "session": 1,
    "destination": 1,
    "reply": 2,
    "cache": 2,
    "sample": 2,
    "batch": 0,
    "text": 0,
    "request": 5,
    "wire_group": 0,
    "descriptor": 0,
    "descriptor_bytes": 0,
    "value": 1,
}
try:
    compiler.compile_reads(
        [
            {
                "peer": 1,
                "properties": [{"profile": "comfoair", "unit": 29, "subunit": 1, "property": p, "cache": True} for p in (4, 8)],
            }
        ],
        1,
    )
except ValueError as error:
    assert "multi-GET" in str(error)
else:
    raise AssertionError("numeric 0x1d:04/08 batch was incorrectly admitted")
assert compiler.compile_reads([{"enabled": False}], 0)["capacities"]["session"] == 0
try:
    compiler.compile_reads([{"peer": 1, "properties": [{"profile": "comfoair", "unit": 41, "subunit": 1, "property": 1}]}], 1)
except ValueError:
    pass
else:
    raise AssertionError("unknown/unavailable logging property admitted")

# Accepted 1D/8 selector1 uint8 raw result is selectable; no BOOL substitution.
mode8 = compiler.compile_reads(
    [{"peer": 1, "properties": [{"profile": "comfoair", "unit": 0x1D, "subunit": 1, "property": 8, "cache": True}]}], 1
)
assert mode8["selections"][0]["selector"] == 1 and mode8["selections"][0]["read_part"] == 0x10
# Accepted NODE 01/01/20 GET is caller-local TEXT capped at its declared 32-byte
# local decode capacity; empty NUL-only replies are valid. The aggregate stays
# review-only.
node20 = {"profile": "comfoair", "unit": 1, "subunit": 1, "property": 20, "text_capacity": 32, "cache": True}
node_plan = compiler.compile_reads([{"peer": 1, "properties": [dict(node20)]}], 1)
assert node_plan["capacities"] == {
    "selection": 1,
    "group": 1,
    "session": 1,
    "destination": 1,
    "reply": 32,
    "cache": 1,
    "sample": 32,
    "batch": 0,
    "text": 32,
    "request": 5,
    "wire_group": 0,
    "descriptor": 0,
    "descriptor_bytes": 0,
    "value": 1,
}
try:
    compiler.compile_reads([{"peer": 1, "properties": [dict(node20, text_capacity=33)]}], 1)
except ValueError as error:
    assert "local" in str(error)
else:
    raise AssertionError("NODE local text budget beyond declared local capacity admitted")
try:
    compiler.compile_reads([{"peer": 1, "properties": [dict(node20, text_capacity=0)]}], 1)
except ValueError as error:
    assert "budget" in str(error)
else:
    raise AssertionError("NODE TEXT without explicit local budget admitted")

# Exact scoped TEXT multi-GET policy: NODE 01/01/20 + HMI 0x1a/1/4 pair, and
# the existing one-member HMI form. General NODE rows, numeric batches, NODE
# alone in multi-GET and extra members are rejected.
pair_members = [
    {"profile": "comfoair", "unit": 1, "subunit": 1, "property": 20, "cache": True, "text_capacity": 16},
    {"profile": "comfoair", "unit": 26, "subunit": 1, "property": 4, "cache": True, "text_capacity": 16},
]
pair_plan = compiler.compile_reads([{"peer": 1, "properties": pair_members}], 1)
assert pair_plan["capacities"] == {
    "selection": 2,
    "group": 1,
    "session": 1,
    "destination": 1,
    "reply": 32,
    "cache": 2,
    "sample": 16,
    "batch": 2,
    "text": 16,
    "request": 10,
    "wire_group": 2,
    "descriptor": 0,
    "descriptor_bytes": 0,
    "value": 2,
}
assert pair_plan["groups"] == [{"peer": 1, "first": 0, "count": 2, "multi_get": True}]
reverse_pair = compiler.compile_reads([{"peer": 1, "properties": list(reversed(pair_members))}], 1)
assert reverse_pair["capacities"] == pair_plan["capacities"]
hmi_member = {"profile": "comfoair", "unit": 26, "subunit": 1, "property": 4, "cache": True, "text_capacity": 16}
hmi_plan = compiler.compile_reads([{"peer": 1, "operation": "multi_get", "properties": [hmi_member]}], 1)
assert hmi_plan["capacities"] == {
    "selection": 1,
    "group": 1,
    "session": 1,
    "destination": 1,
    "reply": 16,
    "cache": 1,
    "sample": 16,
    "batch": 1,
    "text": 16,
    "request": 6,
    "wire_group": 1,
    "descriptor": 0,
    "descriptor_bytes": 0,
    "value": 1,
}
for label, prop_list in (
    ("NODE multi-GET alone", [{"profile": "comfoair", "unit": 1, "subunit": 1, "property": 20, "text_capacity": 16}]),
    (
        "other NODE member",
        [{"profile": "comfoair", "unit": 1, "subunit": 1, "property": 8, "text_capacity": 16}, dict(hmi_member)],
    ),
    (
        "numeric batch",
        [
            {"profile": "comfoair", "unit": 29, "subunit": 1, "property": 4},
            {"profile": "comfoair", "unit": 29, "subunit": 1, "property": 8},
        ],
    ),
    ("duplicate HMI", [dict(hmi_member), dict(hmi_member)]),
    (
        "extra member",
        [
            {"profile": "comfoair", "unit": 1, "subunit": 1, "property": 20, "text_capacity": 16},
            dict(hmi_member),
            {"profile": "comfoair", "unit": 1, "subunit": 1, "property": 8, "text_capacity": 16},
        ],
    ),
    ("wrong local budget", [dict(hmi_member, text_capacity=33)]),
):
    try:
        compiler.compile_reads([{"peer": 1, "operation": "multi_get", "properties": prop_list}], 1)
    except ValueError as error:
        assert "multi-GET" in str(error) or "local" in str(error), (label, str(error))
    else:
        raise AssertionError(f"unestablished multi-GET admitted: {label}")
print("read selection resource/safety checks PASS (not assertion-counted)", flush=True)
facts = compiler.load_read_declarations()
assert len(facts["properties"]) == 169 and len(facts["peer_queries"]) == 96


class SubunitScope(TypedDict):
    """Declared property subunit scope."""

    kind: str
    first: int
    last: int


class GateFact(TypedDict):
    """Declared gate kind/detail pair."""

    kind: str
    detail: str


class SetFactsOptional(TypedDict, total=False):
    """Optional SET-only facts beyond the required SET gate."""

    rejects_empty_first_byte: bool
    text_max_bytes: int


class SetFacts(SetFactsOptional):
    """Declared SET-only facts kept separate from top-level GET facts."""

    gate: GateFact


class ReadDecode(TypedDict):
    """Declared TEXT decode-mode metadata."""

    mode: str
    max_bytes: int | None


class WriteBound(TypedDict):
    """Declared SET TEXT write bound."""

    max_bytes: int


class TextContract(TypedDict):
    """Declared TEXT read/write facts for one property."""

    capacity_source: str
    oem_input_capacity_bytes: int | None
    read_decode: ReadDecode
    local_encoded_capacity_incl_nul: int | None
    nul_terminated: bool
    multi_get: bool
    write_bound: NotRequired[WriteBound]


class ReadContract(TypedDict):
    """Declared GET operation facts for one property."""

    range_query: str
    side_effects: str


class PropertyFact(TypedDict):
    """Validated shared declaration facts consumed by the P5 tests."""

    profile: str
    unit: int
    property: int
    selector: int
    type: str
    width: int | None
    eligibility: str
    subunit_scope: SubunitScope
    gate: GateFact | None
    set_facts: NotRequired[SetFacts]
    text: TextContract | None
    read: ReadContract


class TextRowPin(TypedDict):
    """Literal TEXT-row pin from the frozen fixture."""

    capacity_source: str
    oem_input_capacity_bytes: int | None
    read_decode_max_bytes: int | None
    local_encoded_capacity_incl_nul: int | None
    write_bound_max_bytes: int | None
    multi_get: bool
    sweep_capacity: int


class GatePins(TypedDict):
    """Literal gate histogram/detail pins."""

    gate_absent_rows: int
    gate_none_rows: int
    non_default_detail: dict[str, GateFact]


class PartCounts(TypedDict):
    """Literal per-part admitted/denied counts and denial histogram."""

    admitted: int
    denied: int
    total: int
    denial_reasons: dict[str, int]


class FixtureData(TypedDict):
    """Frozen literal admission fixture loaded from tests/fixtures."""

    schema: str
    source_declarations_sha256: str
    marker_errors: dict[str, str]
    counts: dict[str, dict[str, PartCounts]]
    declared_rows: list[str]
    expanded_rows: list[str]
    text_rows: dict[str, TextRowPin]
    gate_pins: GatePins
    set_facts_pins: dict[str, SetFacts]
    selector_0x00_0x0b_rows: list[str]
    policy_denial_keys: dict[str, list[str]]
    description: str


fixture_path = ROOT / "tests/fixtures/read_admission_expected.json"
fixture: FixtureData = json.loads(fixture_path.read_text(encoding="utf-8"))
assert fixture["schema"] == "zehnder-read-admission-expected-compact/1"
declarations_path = ROOT / "components/zehnder_comfoair_q/protocol_declarations.json"
assert hashlib.sha256(declarations_path.read_bytes()).hexdigest() == fixture["source_declarations_sha256"]
marker_errors = fixture["marker_errors"]
assert set(marker_errors) == {"D", "L", "G", "R", "P"}


def parse_admission_rows(entries: Sequence[str], expected_total: int) -> dict[str, list[str | None]]:
    """Parse frozen literal key:xyz rows into expected outcomes per part."""
    parsed: dict[str, list[str | None]] = {}
    for entry in entries:
        key, markers = entry.split(":", 1)
        assert len(markers) == 3 and key not in parsed, entry
        parsed[key] = [None if marker == "A" else marker_errors[marker] for marker in markers]
    assert len(parsed) == expected_total, len(parsed)
    return parsed


declared_rows = parse_admission_rows(fixture["declared_rows"], 169)
expanded_rows = parse_admission_rows(fixture["expanded_rows"], 285)
fact_by_key: dict[str, PropertyFact] = {}
for fact in facts["properties"]:
    scope = fact["subunit_scope"]
    subunit = scope["first"] if scope["kind"] == "range" else 0
    key = f"{fact['unit']}/{subunit}/{fact['property']}"
    assert key not in fact_by_key
    typed_fact: PropertyFact = fact
    fact_by_key[key] = typed_fact
assert list(fact_by_key) == list(declared_rows), "declarations row order/content drifted from literal fixture"
expanded_fact_by_key: dict[str, PropertyFact] = {}
for key, fact in fact_by_key.items():
    scope = fact["subunit_scope"]
    subunits = list(range(scope["first"], scope["last"] + 1)) if scope["kind"] == "range" else [0]
    for subunit in subunits:
        expanded_key = f"{fact['unit']}/{subunit}/{fact['property']}"
        assert expanded_key not in expanded_fact_by_key
        expanded_fact_by_key[expanded_key] = fact
assert set(expanded_fact_by_key) == set(expanded_rows) and len(expanded_fact_by_key) == 285

# Literal declaration facts: TEXT caller-local decode bounds vs SET write bounds,
# gate/SET-only fact distinctions, and field identities.
text_pins = fixture["text_rows"]
assert set(text_pins) == {key for key, fact in fact_by_key.items() if fact["type"] == "text"}
for key, pin in text_pins.items():
    fact = fact_by_key[key]
    text_contract = fact["text"]
    assert text_contract is not None
    assert text_contract["capacity_source"] == pin["capacity_source"] == "caller-local"
    assert (text_contract["oem_input_capacity_bytes"] is None) == (pin["oem_input_capacity_bytes"] is None)
    assert pin["oem_input_capacity_bytes"] is None
    assert text_contract["read_decode"]["mode"] == "caller-local"
    assert (text_contract["read_decode"]["max_bytes"] is None) == (pin["read_decode_max_bytes"] is None)
    assert pin["read_decode_max_bytes"] is None
    assert text_contract["local_encoded_capacity_incl_nul"] == pin["local_encoded_capacity_incl_nul"]
    assert (text_contract.get("write_bound") or {}).get("max_bytes") == pin["write_bound_max_bytes"]
    assert text_contract["nul_terminated"] is True
    assert text_contract["multi_get"] is pin["multi_get"]
assert fixture["text_rows"]["1/1/13"]["sweep_capacity"] == 3
assert fixture["text_rows"]["1/1/20"]["local_encoded_capacity_incl_nul"] == 32
assert fixture["text_rows"]["26/1/4"]["local_encoded_capacity_incl_nul"] == 32
text_capacity_by_key: dict[str, int] = {}
for key, pin in text_pins.items():
    fact = fact_by_key[key]
    scope = fact["subunit_scope"]
    subunits = list(range(scope["first"], scope["last"] + 1)) if scope["kind"] == "range" else [0]
    for subunit in subunits:
        text_capacity_by_key[f"{fact['unit']}/{subunit}/{fact['property']}"] = pin["sweep_capacity"]
assert set(text_capacity_by_key) == {key for key, fact in expanded_fact_by_key.items() if fact["type"] == "text"}

gate_non_default = fixture["gate_pins"]["non_default_detail"]
gate_absent = 0
gate_none = 0
for key, fact in fact_by_key.items():
    gate = fact["gate"]
    if gate is None:
        gate_absent += 1
        assert key not in gate_non_default
    else:
        assert gate["kind"] == "none", (key, gate)
        gate_none += 1
        if key in gate_non_default:
            assert gate == gate_non_default[key], (key, gate)
        else:
            assert gate["detail"] == "none", (key, gate)
assert gate_absent == fixture["gate_pins"]["gate_absent_rows"] == 98
assert gate_none == fixture["gate_pins"]["gate_none_rows"] == 71
for key, pin in gate_non_default.items():
    assert fact_by_key[key]["gate"] == pin
set_facts_pins = fixture["set_facts_pins"]
assert set(set_facts_pins) == {key for key, fact in fact_by_key.items() if "set_facts" in fact}
for key, pin in set_facts_pins.items():
    actual_set_facts = fact_by_key[key].get("set_facts")
    assert actual_set_facts == pin, (key, actual_set_facts)
for key, selector, type_name, width in (("30/1/10", 6, "int16", 2), ("30/1/17", 2, "uint16", 2)):
    fact = fact_by_key[key]
    gate = fact["gate"]
    set_facts = fact.get("set_facts")
    assert gate is not None and set_facts is not None
    assert (fact["selector"], fact["type"], fact["width"]) == (selector, type_name, width)
    assert fact["eligibility"] == "control" and fact["read"]["range_query"] == "range+step"
    assert gate["kind"] == "none" and set_facts["gate"]["kind"] == "set-only-condition"
    assert declared_rows[key] == [None, None, None]
for key in ("22/1/2", "25/1/4", "25/1/5"):
    fact = fact_by_key[key]
    gate = fact["gate"]
    set_facts = fact.get("set_facts")
    assert gate is not None and set_facts is not None
    assert fact["eligibility"] == "review-only" and fact["read"]["side_effects"] == "none-proven"
    assert gate["kind"] == "none" and set_facts["gate"]["kind"] == "application-mode-4-5"
    assert declared_rows[key] == [marker_errors["R"]] * 3
for key in ("1/1/8", "1/1/11", "1/1/12", "1/1/13"):
    fact = fact_by_key[key]
    gate = fact["gate"]
    set_facts = fact.get("set_facts")
    assert gate is not None and set_facts is not None
    assert gate["kind"] == "none" and fact["read"]["side_effects"] == "none-proven"
    assert set_facts["gate"]["kind"] == "application-mode-4-5"
for key in ("1/1/6", "1/1/7", "1/1/9", "1/1/10", "2/1/5"):
    assert fact_by_key[key]["selector"] == 0x0B and fact_by_key[key]["read"]["range_query"] == "not-rangeable"
selector_rows = set(fixture["selector_0x00_0x0b_rows"])
assert selector_rows == {key for key, fact in fact_by_key.items() if fact["selector"] in (0x00, 0x0B)}
for key in selector_rows:
    fact = fact_by_key[key]
    assert fact["read"]["range_query"] == "not-rangeable", (key, fact["read"]["range_query"])
    assert declared_rows[key][1] is not None and declared_rows[key][2] is not None, key
policy_keys = set(fixture["policy_denial_keys"]["schedule_0x15_1_subunits_1_to_10"])
policy_keys.update(fixture["policy_denial_keys"]["node_text_0x01"])
assert policy_keys == {
    "21/1/1",
    "21/2/1",
    "21/3/1",
    "21/4/1",
    "21/5/1",
    "21/6/1",
    "21/7/1",
    "21/8/1",
    "21/9/1",
    "21/10/1",
    "1/1/8",
    "1/1/11",
    "1/1/12",
    "1/1/13",
}
for key in policy_keys:
    fact_key = key if key in fact_by_key else "21/1/1"
    fact = fact_by_key[fact_key]
    assert fact["eligibility"] == "review-only" and fact["read"]["side_effects"] == "none-proven"
    if key.startswith("1/"):
        gate = fact["gate"]
        assert gate is not None and gate["kind"] == "none"
    else:
        assert fact["gate"] is None and fact["read"]["range_query"] == "range+step"
    assert expanded_rows[key] == [marker_errors["R"]] * 3


def compile_single_member(key: str, fact: PropertyFact, part: str) -> str | None:
    """Compile one single-property read and return None or the exact error string."""
    subunit = int(key.split("/")[1])
    member: dict[str, object] = {
        "profile": fact["profile"],
        "unit": fact["unit"],
        "subunit": subunit,
        "property": fact["property"],
        "read_part": part,
    }
    if fact["type"] == "text":
        member["text_capacity"] = text_capacity_by_key[key]
    try:
        compiler.compile_reads([{"peer": 1, "properties": [member]}], 1)
    except ValueError as error:
        return str(error)
    return None


observed_counts = {
    scope: {part: {"admitted": 0, "denied": 0, "reasons": {}} for part in ("actual", "range", "step")}
    for scope in ("declared", "expanded")
}
for scope_name, rows, lookup in (
    ("declared", declared_rows, fact_by_key),
    ("expanded", expanded_rows, expanded_fact_by_key),
):
    for key, expected_outcomes in rows.items():
        fact = lookup[key]
        for index, part in enumerate(("actual", "range", "step")):
            actual_error = compile_single_member(key, fact, part)
            assert actual_error == expected_outcomes[index], (scope_name, key, part, actual_error, expected_outcomes[index])
            bucket = observed_counts[scope_name][part]
            if actual_error is None:
                bucket["admitted"] += 1
            else:
                bucket["denied"] += 1
                bucket["reasons"][actual_error] = bucket["reasons"].get(actual_error, 0) + 1
for scope_name in ("declared", "expanded"):
    for part in ("actual", "range", "step"):
        literal = fixture["counts"][scope_name][part]
        observed = observed_counts[scope_name][part]
        assert observed["admitted"] == literal["admitted"] and observed["denied"] == literal["denied"], (
            scope_name,
            part,
            observed,
            literal,
        )
        assert observed["reasons"] == literal["denial_reasons"], (scope_name, part, observed["reasons"])
assert observed_counts["declared"]["actual"]["admitted"] == 131 and observed_counts["declared"]["range"]["admitted"] == 109
assert observed_counts["declared"]["step"]["admitted"] == 109
assert observed_counts["expanded"]["actual"]["admitted"] == 174 and observed_counts["expanded"]["range"]["admitted"] == 139
assert observed_counts["expanded"]["step"]["admitted"] == 139

# RF lazy-state-initialization GET is denied by its accepted side_effect fact;
# NODE 01/08,0b,0c,0d and SCHEDULE 0x15/1/01 are withheld as scoped P7 policy;
# NODE 01/01/20 is admitted only through its explicit operation-scoped GET facts.
for unit, prop, fragment in (
    (0x1B, 2, "lazy-state-initialization-possible"),
    (1, 8, "review-only/unresolved"),
    (1, 11, "review-only/unresolved"),
    (1, 12, "review-only/unresolved"),
    (1, 13, "review-only/unresolved"),
    (0x15, 1, "review-only/unresolved"),
):
    candidate: dict[str, object] = {"profile": "comfoair", "unit": unit, "subunit": 1, "property": prop}
    if unit == 1:
        candidate["text_capacity"] = 3 if prop == 13 else 16
    try:
        compiler.compile_reads([{"peer": 1, "properties": [candidate]}], 1)
    except ValueError as error:
        assert fragment in str(error), (unit, prop, str(error))
    else:
        raise AssertionError(f"blocked read admitted: {unit:#x}/{prop:#x}")
# 0x1E/0x0A and 0x1E/0x11 control GETs are ungated and admitted for all parts.
for prop in (0x0A, 0x11):
    for part in ("actual", "range", "step"):
        plan = compiler.compile_reads(
            [
                {
                    "peer": 1,
                    "properties": [{"profile": "comfoair", "unit": 0x1E, "subunit": 1, "property": prop, "read_part": part}],
                }
            ],
            1,
        )
        assert plan["selections"][0]["read_part"] == {"actual": 0x10, "range": 0x20, "step": 0x40}[part]
# Selector-0/0x0B descriptors remain denied while their ACTUAL reads stay admitted.
for unit, prop in ((0x17, 2), (0x01, 6)):
    for part in ("range", "step"):
        try:
            compiler.compile_reads(
                [
                    {
                        "peer": 1,
                        "properties": [{"profile": "comfoair", "unit": unit, "subunit": 1, "property": prop, "read_part": part}],
                    }
                ],
                1,
            )
        except ValueError as error:
            assert "selected RANGE or STEP contract" in str(error), (unit, prop, part, str(error))
        else:
            raise AssertionError(f"non-rangeable selector descriptor admitted: {unit:#x}/{prop:#x}/{part}")
# Other reset-capable / mutating-reset reads remain denied.
for unit, prop in ((25, 2), (27, 2)):
    try:
        compiler.compile_reads(
            [{"peer": 1, "properties": [{"profile": "comfoair", "unit": unit, "subunit": 1, "property": prop}]}], 1
        )
    except ValueError as error:
        assert "side effect" in str(error), str(error)
    else:
        raise AssertionError(f"reset/mutating-capable property admitted: {unit:#x}/{prop:#x}")
for query in facts["peer_queries"]:
    try:
        compiler.compile_reads([{"peer": 1, "properties": [{"peer_query": query["index"], "subunit": 1}]}], 1)
    except ValueError as error:
        assert "review-only" in str(error)
    else:
        raise AssertionError("review-only peer was promoted")
for query in facts["read_constructors"]:
    try:
        compiler.compile_reads([{"peer": 1, "properties": [{"read_constructor": query["key"], "subunit": 1}]}], 1)
    except ValueError as error:
        assert "procedure admission" in str(error)
    else:
        raise AssertionError("read procedure was silently changed into a property GET")
print(
    "full shared fact admission: 169 declared rows x actual/range/step (131/38, 109/60, 109/60) and 285 expanded identities x actual/range/step (174/111, 139/146, 139/146) match the frozen literal fixture/error histogram; gate/set_facts literal pins and P7 withholding policy rows matched; RF/device-reset side effects, 1E/0A/11 control GETs, selector-0/0x0B descriptors, scoped TEXT pair, 96 peer queries and 21 procedures checked",
    flush=True,
)


def host(empty: bool = False) -> None:
    """Build and execute the selected or zero-selection host read check."""
    name = f"read-{MODE}-" + ("zero" if empty else "selected")
    code = (
        (
            "esphome::test_canbus::check(!id(reader).request(0) && id(test_bus).sent.empty(),"
            '"empty optional reader has no sessions and no TX"); std::exit(esphome::test_canbus::failures ? 1 : 0);'
        )
        if empty
        else (ROOT / "tests/read_host_checks.cpp").read_text()
    )
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "build_flags": FLAGS,
            "includes": [str(ROOT / "tests/read_test_helpers.h")],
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
            "pdo_selection": [{"endpoint": 81, "receive": "wildcard", "cache": True, "expose": False}],
        },
        "zehnder_comfoair_read": {
            "id": "reader",
            "zehnder_id": "comfoair",
            "concurrency": 0 if empty else 1,
            "groups": []
            if empty
            else groups
            + [
                {
                    "peer": 1,
                    "operation": "multi_get",
                    "properties": [
                        {
                            "profile": "comfoair",
                            "unit": 1,
                            "subunit": 1,
                            "property": 20,
                            "cache": True,
                            "expose": True,
                            "text_capacity": 16,
                        },
                        {
                            "profile": "comfoair",
                            "unit": 26,
                            "subunit": 1,
                            "property": 4,
                            "cache": True,
                            "expose": True,
                            "text_capacity": 16,
                        },
                    ],
                }
            ],
        },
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
host(True)


def callbacks() -> None:
    """Real host: per-source callbacks/ids, stale tokens, reentry gating,
    repeated groups, exhausted legacy guard failure and enabled listener count."""
    name = f"read-{MODE}-callbacks"
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "build_flags": FLAGS,
            "includes": [str(ROOT / "tests/read_test_helpers.h"), str(ROOT / "tests/read_callback_checks.h")],
        },
        "host": {},
        "logger": {"level": "DEBUG"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {"id": "comfoair", "canbus_id": "test_bus"},
        "zehnder_comfoair_read": {
            "id": "reader",
            "zehnder_id": "comfoair",
            "concurrency": 3,
            "groups": [
                {
                    "peer": 1,
                    "properties": [
                        {"profile": "comfoair", "unit": 28, "subunit": 1, "property": 3, "cache": True, "expose": True}
                    ],
                },
                {
                    "peer": 1,
                    "properties": [
                        {"profile": "comfoair", "unit": 29, "subunit": 1, "property": 4, "cache": True, "expose": True}
                    ],
                },
                {
                    "peer": 1,
                    "properties": [
                        {"profile": "comfoair", "unit": 28, "subunit": 1, "property": 2, "cache": True, "expose": True}
                    ],
                },
            ],
            "on_reported": [
                {
                    "then": [
                        {
                            "lambda": """
                zehnder_read_test::record_callback(index, commit_id);
                zehnder_read_test::reentry_request_result = id(reader).request(0);
                zehnder_read_test::reentry_cancel_result = id(reader).cancel(index);
            """
                        }
                    ]
                }
            ],
        },
    }
    first = r"""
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
    """
    second = r"""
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
      const auto error_before = millis();
      bus.receive_frame(error_reply, {0x1f});
      const auto error_after = millis();
      RmiOutcome error_outcome;
      check(readcore.copy_outcome(0, error_outcome) &&
            error_outcome.status == RmiOutcomeStatus::ERROR &&
            error_outcome.origin == RmiOutcomeOrigin::REMOTE &&
            error_outcome.local_cause == RmiLocalCause::NONE &&
            error_outcome.remote_error_known &&
            error_outcome.remote_error == RmiWireError::PERMISSION_DENIED &&
            error_outcome.remote_error_code == 0x1f &&
            error_outcome.completed_ms == error_outcome.received_ms &&
            uint32_t(error_outcome.completed_ms - error_before) <= uint32_t(error_after - error_before),
            "real host preserves remote error origin, raw code and frame-time completion");
      const auto error_completed = error_outcome.completed_ms;
      readcore.loop();
      check(readcore.copy_outcome(0, error_outcome) && error_outcome.completed_ms == error_completed,
            "repeated error outcome copy and loop retain completion time");
      check(zehnder_read_test::callback_count == 4 &&
            readcore.copy_reported(0, sample) && sample.value.raw == 0 && sample.commit_id == new_id,
            "remote error produces no accepted-source callback or state overwrite");
      check(bus.sent.size() == sent_before_error, "error outcome emits no unintended TX");
      check(readcore.request(1), "explicit read starts for cancel completion check");
      const auto cancel_before = millis();
      check(readcore.cancel(1), "active read cancels at local instant");
      const auto cancel_after = millis();
      RmiOutcome cancel_outcome;
      check(readcore.copy_outcome(1, cancel_outcome) &&
            cancel_outcome.status == RmiOutcomeStatus::CANCELLED &&
            cancel_outcome.origin == RmiOutcomeOrigin::LOCAL &&
            cancel_outcome.local_cause == RmiLocalCause::CANCELLED &&
            cancel_outcome.received_ms == 0 &&
            uint32_t(cancel_outcome.completed_ms - cancel_before) <= uint32_t(cancel_after - cancel_before),
            "component cancel outcome retains actual cancel completion time without reply frame");
      const auto cancel_completed = cancel_outcome.completed_ms;
      readcore.loop();
      check(readcore.copy_outcome(1, cancel_outcome) && cancel_outcome.completed_ms == cancel_completed,
            "repeated cancel outcome copy retains completion time");
    """
    third = r"""
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      auto &readcore = *id(reader);
      zehnder_read_test::timeout_start_ms = millis();
      check(readcore.request(2), "explicit read starts for delayed timeout completion check");
    """
    fourth = r"""
      using namespace zehnder_comfoair_q;
      using esphome::test_canbus::check;
      auto &readcore = *id(reader);
      auto &bus = *id(test_bus);
      const auto timeout_start = zehnder_read_test::timeout_start_ms;
      const auto sent_before_timeout = bus.sent.size();
      readcore.loop();
      const auto loop_after = millis();
      RmiOutcome timeout_outcome;
      check(readcore.copy_outcome(2, timeout_outcome) &&
            timeout_outcome.status == RmiOutcomeStatus::TIMEOUT &&
            timeout_outcome.origin == RmiOutcomeOrigin::LOCAL &&
            timeout_outcome.local_cause == RmiLocalCause::TIMEOUT &&
            timeout_outcome.received_ms == 0 &&
            uint32_t(timeout_outcome.completed_ms - timeout_start) >= 1000u &&
            uint32_t(timeout_outcome.completed_ms - timeout_start) <= uint32_t(loop_after - timeout_start) &&
            timeout_outcome.completed_ms != 0u &&
            bus.sent.size() == sent_before_timeout,
            "component timeout outcome retains actual expiry completion time distinct from absent frame");
      const auto timeout_completed = timeout_outcome.completed_ms;
      readcore.loop();
      check(readcore.copy_outcome(2, timeout_outcome) &&
            timeout_outcome.completed_ms == timeout_completed,
            "repeated timeout outcome copy and loop retain completion time");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    """
    config["esphome"]["on_boot"] = [
        {
            "priority": -100,
            "then": [
                {"lambda": first},
                {"delay": "1100ms"},
                {"lambda": second},
                {"delay": "1100ms"},
                {"lambda": third},
                {"delay": "1100ms"},
                {"lambda": fourth},
            ],
        }
    ]
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    generated = (BUILD / name / "src/main.cpp").read_text()
    assert "if (!comfoair->configure_frame_listeners(2)) comfoair->mark_failed();" in generated
    run(name + "-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


def check_listener_count_helper() -> None:
    """Check enabled/empty/all-disabled/no-read/malformed listener-count cases."""
    import importlib.util
    import sys

    from esphome import config_validation as cv  # noqa: F401  (loads ESPHome environment)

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


def runtime_admission_host() -> None:
    """Real host: callback exposure gate and direct public C++ admission negatives."""
    name = f"read-{MODE}-runtime-admission"
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "build_flags": FLAGS,
            "includes": [str(ROOT / "tests/read_test_helpers.h"), str(ROOT / "tests/read_callback_checks.h")],
        },
        "host": {},
        "logger": {"level": "DEBUG"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {"id": "comfoair", "canbus_id": "test_bus"},
        "zehnder_comfoair_read": {
            "id": "reader",
            "zehnder_id": "comfoair",
            "concurrency": 2,
            "groups": [
                {
                    "peer": 1,
                    "properties": [
                        {
                            "profile": "comfoair",
                            "unit": 0x1C,
                            "subunit": 1,
                            "property": 3,
                            "cache": True,
                            "expose": False,
                        }
                    ],
                },
                {
                    "peer": 1,
                    "properties": [
                        {
                            "profile": "comfoair",
                            "unit": 0x1D,
                            "subunit": 1,
                            "property": 4,
                            "cache": True,
                            "expose": True,
                        }
                    ],
                },
            ],
            "on_reported": [{"then": [{"lambda": "zehnder_read_test::record_callback(index, commit_id);"}]}],
        },
    }
    lambda_code = r"""
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      auto &readcore = *id(reader);
      auto &parent = *id(comfoair);
      check(bus.sent.empty() && bus.requests.empty(), "runtime admission config has no startup TX");
      check(readcore.request(0), "cache-only explicit GET starts");
      check(bus.sent.size() == 1 && bus.sent.back().data[0] == 1 && bus.sent.back().data[1] == 0x1c &&
            bus.sent.back().data[4] == 3,
            "cache-only request exact identity");
      bus.receive_frame(response_id(bus.sent.back().can_id), {0x34, 0x12});
      ZehnderComfoAirRead::Sample sample;
      check(readcore.copy_reported(0, sample) && sample.value.raw == 0x1234 && sample.commit_id != 0,
            "cache-only accepted commit retains exact sample");
      check(zehnder_read_test::callback_count == 0,
            "configured on_reported does not fire for cache-only source");
      const auto cache_id = sample.commit_id;
      check(!readcore.copy_for_serve(0, cache_id, sample),
            "cache-only source is not serve-exposed");
      check(readcore.request(1), "exposed explicit GET starts");
      check(bus.sent.size() == 2 && bus.sent.back().data[1] == 0x1d,
            "exposed request exact identity");
      bus.receive_frame(response_id(bus.sent.back().can_id), {2});
      check(zehnder_read_test::callback_count == 1 && zehnder_read_test::callback_indices[0] == 1 &&
            zehnder_read_test::callback_ids[0] != 0,
            "on_reported fires only for expose:true source after accepted commit");
      check(readcore.copy_for_serve(1, zehnder_read_test::callback_ids[0], sample) &&
            sample.source == ReadSource{1, 29, 1, 4},
            "exposed accepted event serves its own source");
      const auto sent_before = bus.sent.size();
      auto expect_get_denied = [&](const char *label, const RmiGetRequest &req, Representation rep,
                                   std::size_t text_cap) {
        RmiEngine<1, 1, 64> engine;
        RmiOutbound outbound;
        const auto result = engine.start_get(1, req, rep, text_cap, 1, 100, outbound);
        check(result != RmiStartResult::STARTED && engine.active_count() == 0 &&
              engine.completed_count() == 0 && outbound.count == 0,
              label);
      };
      expect_get_denied("runtime denies RF 1B/2 ACTUAL", {0x1B, 1, 2, 0x10}, Representation::BOOL, 0);
      expect_get_denied("runtime denies preheater 19/2 ACTUAL", {0x19, 1, 2, 0x10},
                        Representation::BOOL, 0);
      expect_get_denied("runtime denies SCHEDULE 15/1/1 policy", {0x15, 1, 1, 0x10},
                        Representation::UINT8, 0);
      expect_get_denied("runtime denies NODE 01/08 policy", {1, 1, 8, 0x10}, Representation::TEXT, 16);
      expect_get_denied("runtime denies selector-0 RANGE", {0x17, 2, 2, 0x20}, Representation::BOOL, 0);
      expect_get_denied("runtime denies representation mismatch", {0x1D, 1, 8, 0x10},
                        Representation::UINT16, 0);
      expect_get_denied("runtime denies combined part", {0x1C, 1, 3, 0x30}, Representation::UINT16, 0);
      expect_get_denied("runtime denies text over local bound", {1, 1, 20, 0x10}, Representation::TEXT, 33);
      RmiEngine<1, 1, 64> multi_engine;
      RmiOutbound multi_out;
      RmiMultiGetBindingItem node_alone_item{1, 1, 20, Representation::TEXT, 0x10, 16};
      RmiMultiGetBinding node_alone{&node_alone_item, 1};
      const auto node_alone_result = multi_engine.start_multi_get(1, node_alone, 1, 200, multi_out);
      check(node_alone_result != RmiStartResult::STARTED && multi_engine.active_count() == 0 &&
            multi_engine.completed_count() == 0 && multi_out.count == 0,
            "runtime denies NODE multi-GET without HMI member");
      RmiEngine<1, 1, 64> positive;
      RmiOutbound positive_out;
      check(positive.start_get(1, {0x1C, 1, 3, 0x10}, Representation::UINT16, 0, 1, 400, positive_out) ==
            RmiStartResult::STARTED && positive.active_count() == 1 && positive_out.count == 1 &&
            positive_out.frames[0].length == 5 && positive_out.frames[0].data[4] == 3,
            "direct public admitted GET still starts with exact request");
      std::vector<ReadSelection> rf_selections = {
        {{1, 0x1B, 1, 2}, Representation::BOOL, 0, false, false, RmiGetType::ACTUAL},
        {{1, 0x1C, 1, 3}, Representation::UINT16, 0, false, false, RmiGetType::ACTUAL},
      };
      std::vector<ReadGroup> two_single_groups = {{1, 0, 1, false}, {1, 1, 1, false}};
      ZehnderComfoAirRead fresh_rf;
      fresh_rf.set_parent(&parent);
      check(!fresh_rf.configure(rf_selections, two_single_groups),
            "public configure rejects RF hand-built selection");
      std::vector<ReadSelection> numeric_selections = {
        {{1, 0x1C, 1, 3}, Representation::UINT16, 0, false, false, RmiGetType::ACTUAL},
        {{1, 0x1D, 1, 4}, Representation::UINT8, 0, false, false, RmiGetType::ACTUAL},
      };
      std::vector<ReadGroup> numeric_groups = {{1, 0, 2, true}, {1, 0, 1, false}};
      ZehnderComfoAirRead fresh_batch;
      fresh_batch.set_parent(&parent);
      check(!fresh_batch.configure(numeric_selections, numeric_groups),
            "public configure rejects non-scoped multi-GET group");
      std::vector<ReadSelection> selector_selections = {
        {{1, 0x17, 2, 2}, Representation::BOOL, 0, false, false, RmiGetType::RANGE},
        {{1, 0x1C, 1, 3}, Representation::UINT16, 0, false, false, RmiGetType::ACTUAL},
      };
      ZehnderComfoAirRead fresh_selector;
      fresh_selector.set_parent(&parent);
      check(!fresh_selector.configure(selector_selections, two_single_groups),
            "public configure rejects selector-0 RANGE selection");
      check(bus.sent.size() == sent_before && bus.requests.empty(),
            "runtime admission negatives and configure rejections transmit no frame");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    """
    config["esphome"]["on_boot"] = [{"priority": -100, "then": [{"lambda": lambda_code}]}]
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    run(name + "-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


def reverse_pair_host() -> None:
    """Real host: HMI-first reverse-order scoped TEXT pair with fragmented reply."""
    name = f"read-{MODE}-reverse-pair"
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "build_flags": FLAGS,
            "includes": [str(ROOT / "tests/read_test_helpers.h")],
        },
        "host": {},
        "logger": {"level": "DEBUG"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {"id": "comfoair", "canbus_id": "test_bus"},
        "zehnder_comfoair_read": {
            "id": "reader",
            "zehnder_id": "comfoair",
            "concurrency": 1,
            "groups": [
                {
                    "peer": 1,
                    "properties": [
                        {
                            "profile": "comfoair",
                            "unit": 0x1A,
                            "subunit": 1,
                            "property": 4,
                            "cache": True,
                            "expose": True,
                            "text_capacity": 16,
                        },
                        {
                            "profile": "comfoair",
                            "unit": 1,
                            "subunit": 1,
                            "property": 20,
                            "cache": True,
                            "expose": True,
                            "text_capacity": 16,
                        },
                    ],
                }
            ],
        },
    }
    lambda_code = r"""
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      auto &readcore = *id(reader);
      check(bus.sent.empty() && bus.requests.empty(), "reverse-order pair has no startup TX");
      check(readcore.request(0), "HMI-first scoped TEXT pair starts");
      check(bus.sent.size() == 2, "HMI-first pair request is fragmented into two frames");
      const auto &frame0 = bus.sent[0];
      const auto &frame1 = bus.sent[1];
      check(frame0.can_data_length_code == 8 && frame0.data[0] == 0x00 && frame0.data[1] == 2 &&
            frame0.data[2] == 2 && frame0.data[3] == 0x1a && frame0.data[4] == 1 &&
            frame0.data[5] == 0x11 && frame0.data[6] == 4 && frame0.data[7] == 1,
            "HMI-first pair first request frame exact bytes");
      check(frame1.can_data_length_code == 4 && frame1.data[0] == 0x81 && frame1.data[1] == 1 &&
            frame1.data[2] == 0x11 && frame1.data[3] == 20 && frame1.can_id == frame0.can_id,
            "HMI-first pair second request frame exact bytes");
      const auto reply_id = response_id(frame0.can_id) | (1u << 14);
      ZehnderComfoAirRead::Sample sample;
      bus.receive_frame(reply_id, {0x00, 'h', 'm', 'i', 't', 'e', 'x', 't'});
      check(!readcore.copy_reported(0, sample) && !readcore.copy_reported(1, sample),
            "partial HMI-first fragmented reply has no per-member sample");
      const auto reply_before = millis();
      bus.receive_frame(reply_id, {0x81, 0x00, 0x00});
      const auto reply_after = millis();
      ZehnderComfoAirRead::Sample hmi;
      ZehnderComfoAirRead::Sample node;
      check(readcore.copy_reported(0, hmi) && hmi.source == ReadSource{1, 26, 1, 4} &&
            hmi.representation == Representation::TEXT && hmi.length == 8 && hmi.text_length == 7 &&
            hmi.encoded[0] == 'h' && hmi.encoded[6] == 't' && hmi.encoded[7] == 0,
            "HMI-first pair retains exact HMI text bytes identity and NUL");
      check(readcore.copy_reported(1, node) && node.source == ReadSource{1, 1, 1, 20} &&
            node.representation == Representation::TEXT && node.length == 1 && node.text_length == 0 &&
            node.encoded[0] == 0,
            "HMI-first pair retains exact NODE empty NUL-only bytes identity");
      check(hmi.commit_id != 0 && node.commit_id != 0 && hmi.commit_id != node.commit_id,
            "HMI-first pair gives distinct per-source accepted commit identities");
      check(hmi.received_ms == node.received_ms &&
            uint32_t(node.received_ms - reply_before) <= uint32_t(reply_after - reply_before),
            "HMI-first pair members retain final reply-frame receipt time");
      ZehnderComfoAirRead::Sample served;
      check(readcore.copy_for_serve(0, hmi.commit_id, served) &&
            readcore.copy_for_serve(1, node.commit_id, served) &&
            !readcore.copy_for_serve(0, node.commit_id, served) &&
            !readcore.copy_for_serve(1, hmi.commit_id, served),
            "HMI-first pair per-source serving tokens do not cross sources");
      RmiOutcome outcome;
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::OK &&
            outcome.kind == RmiRequestKind::MULTI_GET && outcome.origin == RmiOutcomeOrigin::NONE &&
            outcome.local_cause == RmiLocalCause::NONE && outcome.completed_ms == outcome.received_ms &&
            uint32_t(outcome.completed_ms - reply_before) <= uint32_t(reply_after - reply_before),
            "HMI-first pair whole-group outcome retains completion time");
      check(bus.sent.size() == 2 && bus.requests.empty(), "HMI-first pair reply/serving emits no TX");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    """
    config["esphome"]["on_boot"] = [{"priority": -100, "then": [{"lambda": lambda_code}]}]
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    run(name + "-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


def mixed_group_host() -> None:
    """Real host: mixed cache-only/exposed grouped pair and cache-false GET."""
    name = f"read-{MODE}-mixed-group"
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "build_flags": FLAGS,
            "includes": [str(ROOT / "tests/read_test_helpers.h"), str(ROOT / "tests/read_callback_checks.h")],
        },
        "host": {},
        "logger": {"level": "DEBUG"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {"id": "comfoair", "canbus_id": "test_bus"},
        "zehnder_comfoair_read": {
            "id": "reader",
            "zehnder_id": "comfoair",
            "concurrency": 1,
            "groups": [
                {
                    "peer": 1,
                    "operation": "multi_get",
                    "properties": [
                        {
                            "profile": "comfoair",
                            "unit": 1,
                            "subunit": 1,
                            "property": 20,
                            "cache": True,
                            "expose": True,
                            "text_capacity": 16,
                        },
                        {
                            "profile": "comfoair",
                            "unit": 26,
                            "subunit": 1,
                            "property": 4,
                            "cache": True,
                            "expose": False,
                            "text_capacity": 16,
                        },
                    ],
                },
                {
                    "peer": 1,
                    "properties": [
                        {
                            "profile": "comfoair",
                            "unit": 28,
                            "subunit": 1,
                            "property": 3,
                            "cache": False,
                            "expose": False,
                        }
                    ],
                },
            ],
            "on_reported": [{"then": [{"lambda": "zehnder_read_test::record_callback(index, commit_id);"}]}],
        },
    }
    lambda_code = r"""
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      auto &readcore = *id(reader);
      check(bus.sent.empty() && bus.requests.empty(), "mixed-expose pair has no startup TX");
      check(readcore.request(0), "mixed-expose grouped pair starts");
      check(bus.sent.size() == 2, "mixed-expose pair request is fragmented into two frames");
      const auto reply_id = response_id(bus.sent[0].can_id) | (1u << 14);
      ZehnderComfoAirRead::Sample node_sample;
      ZehnderComfoAirRead::Sample hmi_sample;
      bus.receive_frame(reply_id, {0x00, 0x00, 'h', 'm', 'i', 't', 'e', 'x'});
      check(!readcore.copy_reported(0, node_sample) && !readcore.copy_reported(1, hmi_sample),
            "partial mixed-expose reply has no member sample");
      const auto reply_before = millis();
      bus.receive_frame(reply_id, {0x81, 't', 0});
      const auto reply_after = millis();
      check(readcore.copy_reported(0, node_sample) &&
            node_sample.source == ReadSource{1, 1, 1, 20} &&
            node_sample.representation == Representation::TEXT && node_sample.length == 1 &&
            node_sample.text_length == 0 && node_sample.encoded[0] == 0,
            "mixed-expose NODE member retains exact NUL-only sample");
      check(readcore.copy_reported(1, hmi_sample) &&
            hmi_sample.source == ReadSource{1, 26, 1, 4} &&
            hmi_sample.representation == Representation::TEXT && hmi_sample.length == 8 &&
            hmi_sample.text_length == 7 && hmi_sample.encoded[0] == 'h' &&
            hmi_sample.encoded[6] == 't' && hmi_sample.encoded[7] == 0,
            "mixed-expose HMI cache-only member retains exact text");
      check(node_sample.commit_id != 0 && hmi_sample.commit_id != 0 &&
            node_sample.commit_id != hmi_sample.commit_id,
            "mixed-expose grouped members get distinct per-source accepted ids");
      check(zehnder_read_test::callback_count == 1 &&
            zehnder_read_test::callback_indices[0] == 0 &&
            zehnder_read_test::callback_ids[0] == node_sample.commit_id,
            "mixed-expose callback fires only for the exposed cached member with its id");
      ZehnderComfoAirRead::Sample served;
      check(readcore.copy_for_serve(0, node_sample.commit_id, served) &&
            served.source == ReadSource{1, 1, 1, 20} &&
            !readcore.copy_for_serve(1, hmi_sample.commit_id, served) &&
            !readcore.copy_for_serve(1, node_sample.commit_id, served) &&
            !readcore.copy_for_serve(0, hmi_sample.commit_id, served),
            "mixed-expose serving token works only for the exposed member");
      RmiOutcome outcome;
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::OK &&
            outcome.kind == RmiRequestKind::MULTI_GET && outcome.origin == RmiOutcomeOrigin::NONE &&
            outcome.local_cause == RmiLocalCause::NONE && outcome.completed_ms == outcome.received_ms &&
            uint32_t(outcome.completed_ms - reply_before) <= uint32_t(reply_after - reply_before),
            "mixed-expose whole-group outcome retains completion time");
      const auto sent_after_pair = bus.sent.size();
      check(readcore.request(1), "cache-false single GET starts after the pair");
      check(bus.sent.size() == sent_after_pair + 1 && bus.sent.back().data[0] == 1 &&
            bus.sent.back().data[1] == 0x1c && bus.sent.back().data[4] == 3,
            "cache-false GET exact request frame");
      bus.receive_frame(response_id(bus.sent.back().can_id), {0x34, 0x12});
      check(!readcore.copy_reported(2, node_sample), "cache-false GET retains no reported sample");
      check(zehnder_read_test::callback_count == 1, "cache-false GET produces no callback");
      check(readcore.copy_outcome(1, outcome) && outcome.status == RmiOutcomeStatus::OK &&
            outcome.kind == RmiRequestKind::GET,
            "cache-false GET keeps a successful validation outcome");
      const auto sent_before_copy = bus.sent.size();
      readcore.loop();
      readcore.copy_reported(0, node_sample);
      readcore.copy_reported(1, hmi_sample);
      check(bus.sent.size() == sent_before_copy && bus.requests.empty(),
            "mixed-expose and cache-false copies/loop emit no TX");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    """
    config["esphome"]["on_boot"] = [{"priority": -100, "then": [{"lambda": lambda_code}]}]
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    run(name + "-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


def served() -> None:
    """Build and execute the real reported-settings package host check."""
    name = f"read-{MODE}-served"
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "build_flags": FLAGS,
            "includes": [str(ROOT / "tests/read_test_helpers.h")],
        },
        "host": {},
        "logger": {"level": "DEBUG"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {"id": "comfoair", "canbus_id": "test_bus"},
    }
    # Read the actual opt-in package, not a second hand-written expected binding.
    package = yaml.safe_load((ROOT / "packages/reported-settings.yml").read_text())
    config.update(package)
    config["sensor"][0]["filters"] = [{"multiply": 2.0}]
    first = r"""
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
      check(id(test_bus).sent.back().data[3] == 0x20, "filter range descriptor request type byte");
      id(test_bus).receive_frame(response_id(id(test_bus).sent.back().can_id), {10, 0, 100, 0});
      ZehnderComfoAirRead::Descriptor range_descriptor;
      check(id(reported_settings).copy_descriptor(2, range_descriptor) &&
            range_descriptor.read_part == RmiGetType::RANGE &&
            range_descriptor.has_range && !range_descriptor.has_actual && !range_descriptor.has_step &&
            range_descriptor.minimum.raw == 10 && range_descriptor.maximum.raw == 100 &&
            range_descriptor.length == 4 && range_descriptor.encoded[0] == 10 &&
            range_descriptor.encoded[1] == 0 && range_descriptor.encoded[2] == 100 &&
            range_descriptor.encoded[3] == 0 && !id(reported_settings).copy_reported(2, snapshot),
            "range descriptor retains sole minimum+maximum presence and exact 4-byte body");
      check(id(reported_settings).request(3), "actual opt-in package filter step descriptor GET");
      check(id(test_bus).sent.back().data[3] == 0x40, "filter step descriptor request type byte");
      id(test_bus).receive_frame(response_id(id(test_bus).sent.back().can_id), {2, 0});
      ZehnderComfoAirRead::Descriptor step_descriptor;
      check(id(reported_settings).copy_descriptor(3, step_descriptor) &&
            step_descriptor.read_part == RmiGetType::STEP &&
            step_descriptor.has_step && !step_descriptor.has_actual && !step_descriptor.has_range &&
            step_descriptor.step.raw == 2 && step_descriptor.length == 2 &&
            step_descriptor.encoded[0] == 2 && step_descriptor.encoded[1] == 0,
            "step descriptor retains sole step presence and exact 2-byte body");
      check(id(test_bus).sent.size() == 4, "publication and filters do not feed commands back");
    """
    delayed = r"""
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      check(id(reported_settings).request(4), "actual opt-in package 1D/8 raw uint8 GET after cooldown");
      check(id(test_bus).sent.back().data[1] == 0x1d && id(test_bus).sent.back().data[3] == 0x10 &&
            id(test_bus).sent.back().data[4] == 8, "1D/8 request identity and actual GET type");
      id(test_bus).receive_frame(response_id(id(test_bus).sent.back().can_id), {2});
      ZehnderComfoAirRead::Sample sample;
      check(id(temperature_profile_mode_reported).state == 2 &&
            id(reported_settings).copy_reported(4, sample) &&
            sample.representation == Representation::UINT8 && sample.value.raw == 2 &&
            sample.length == 1 && sample.encoded[0] == 2,
            "1D/8 raw uint8 result is preserved without BOOL substitution or host inversion");
      check(id(reported_settings).request(0), "new explicit read after lease cooldown");
      id(test_bus).receive_frame(response_id(id(test_bus).sent.back().can_id), {1,0});
      check(!id(reported_settings).copy_for_serve(0, 1, sample), "delayed old event cannot serve a newer sample");
      check(!serve_reported_numeric(id(reported_settings), 0, 1, id(filter_lifetime_reported)),
            "stale serving event does not republish last-good state");
      check(id(filter_lifetime_reported).state == 2 && id(reported_settings).copy_reported(0, sample) && sample.encoded[0] == 1,
            "latest exact sample and processed output stay distinct after delayed work");
      check(id(test_bus).sent.size() == 6, "delayed serving emits no TX");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    """
    config["esphome"]["on_boot"] = [{"priority": -100, "then": [{"lambda": first}, {"delay": "1100ms"}, {"lambda": delayed}]}]
    path = BUILD / f"{name}.yaml"
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
    run(name + "-execute", [BUILD / name / ".pioenvs" / name / "program"], 30)


served()
check_listener_count_helper()
callbacks()
runtime_admission_host()
reverse_pair_host()
mixed_group_host()
