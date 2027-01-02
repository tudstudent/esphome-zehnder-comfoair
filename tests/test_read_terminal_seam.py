"""Terminal-boundary regression for the guarded P5 privileged test bridge.

Runs default-negative and opted-in pure bridge checks, separate default/opt-in
layout checks, and real ESPHome host terminal scenarios through the public
component request/on_can_frame/loop/copy/callback/serving paths with the
accepted P3 RawStateStorePrivilegedTestFixture seeded through the P5 bridge.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
from collections.abc import Sequence
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[1]
MODE = os.environ.get("SCOPE_TEST_MODE", "normal")
BUILD = ROOT / "tests/.esphome" / f"read-terminal-{MODE}"
FLAGS = {
    "normal": [],
    "asan": ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"],
    "bounds": ["-fsanitize=bounds", "-fno-sanitize-recover=all", "-D_GLIBCXX_ASSERTIONS"],
}[MODE]
GUARD = "-DZEHNDER_RAW_STATE_TEST_ACCESS=1"
GUARD_MACRO = "ZEHNDER_RAW_STATE_TEST_ACCESS"
MAX_VALUE = "UINT64_MAX"


def check_contract(condition: bool, contract: str) -> None:
    """Print and record one script-side contract assertion."""
    if not condition:
        raise AssertionError(contract)
    print(f"PASS: {contract}", flush=True)


def run(label: str, argv: Sequence[object], timeout: int = 900) -> None:
    """Run one bounded command, retain its log and exit record, and fail closed."""
    result = subprocess.run(
        [str(x) for x in argv],
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        timeout=timeout,
    )
    BUILD.mkdir(parents=True, exist_ok=True)
    (BUILD / f"{label}.log").write_bytes(result.stdout)
    with (BUILD / "exits.jsonl").open("a", encoding="utf-8") as stream:
        stream.write(json.dumps({"label": label, "argv": [str(x) for x in argv], "exit": result.returncode}) + "\n")
    print(label, result.returncode, flush=True)
    text = result.stdout.decode(errors="replace")
    if label.endswith("-execute"):
        print(text, end="" if text.endswith("\n") else "\n", flush=True)
    elif result.returncode:
        print(text[-12000:], flush=True)
    if result.returncode:
        raise SystemExit(result.returncode)


def node_member(cache: bool = True, expose: bool = True) -> dict[str, object]:
    """Return one scoped NODE 01/01/20 TEXT selection mapping."""
    return {
        "profile": "comfoair",
        "unit": 1,
        "subunit": 1,
        "property": 20,
        "cache": cache,
        "expose": expose,
        "text_capacity": 16,
    }


def hmi_member(cache: bool = True, expose: bool = True) -> dict[str, object]:
    """Return one scoped HMI 0x1a/1/4 TEXT selection mapping."""
    return {
        "profile": "comfoair",
        "unit": 26,
        "subunit": 1,
        "property": 4,
        "cache": cache,
        "expose": expose,
        "text_capacity": 16,
    }


def pair_group(peer: int, node_first: bool, *, node_cache: bool = True) -> dict[str, object]:
    """Build one admitted scoped pair group in the requested binding order.

    A non-cached member must also be non-exposed: configuration rejects
    ``expose`` without ``cache``. This lets a pair group carry exactly one
    cached member for the one-identity reservation check.
    """
    node = node_member(cache=node_cache, expose=node_cache)
    members = [node, hmi_member()] if node_first else [hmi_member(), node]
    return {"peer": peer, "operation": "multi_get", "properties": members}


def host_config(
    name: str,
    groups: list[dict[str, object]],
    lambda_code: str,
    *,
    guard: bool,
) -> Path:
    """Write one real ESPHome host configuration and return its path."""
    build_flags = [*FLAGS, *([GUARD] if guard else [])]
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "build_flags": build_flags,
            "includes": [
                str(ROOT / "tests/read_test_helpers.h"),
                str(ROOT / "tests/read_callback_checks.h"),
                str(ROOT / "tests/support/raw_state_store.h"),
                str(ROOT / "tests/raw_state_test_fixture.h"),
                str(ROOT / "tests/read_privileged_test_fixture.h"),
            ],
            "on_boot": [{"priority": -100, "then": [{"lambda": lambda_code}]}],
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
            "groups": groups,
            "on_reported": [{"then": [{"lambda": "zehnder_read_test::record_callback(index, commit_id);"}]}],
        },
    }
    path = BUILD / f"{name}.yaml"
    BUILD.mkdir(parents=True, exist_ok=True)
    path.write_text(yaml.safe_dump(config, sort_keys=False), encoding="utf-8")
    return path


def check_guard_absent_from_non_seam_inputs() -> None:
    """Verify the guard is absent from production/SDK configs and default hosts."""
    production_inputs = [
        *ROOT.glob("*.yml"),
        *ROOT.glob("boards/*.yml"),
        *ROOT.glob("packages/*.yml"),
        *ROOT.glob("tests/firmware/*.yml"),
        *ROOT.glob("tests/dashboard*_config.yml"),
        ROOT / "Makefile",
        ROOT / "Makefile.common",
        ROOT / "requirements.txt",
    ]
    offenders = [str(path.relative_to(ROOT)) for path in production_inputs if GUARD_MACRO in path.read_text(encoding="utf-8")]
    check_contract(not offenders, f"guard macro absent from production/SDK config and build inputs (offenders={offenders})")
    default_hosts = [
        ROOT / "tests/test_rmi_read.py",
        ROOT / "tests/test_startup.py",
        ROOT / "tests/test_entity_free.py",
        ROOT / "tests/test_selected_host.py",
    ]
    host_offenders = [str(path.relative_to(ROOT)) for path in default_hosts if GUARD_MACRO in path.read_text(encoding="utf-8")]
    check_contract(
        not host_offenders,
        f"default host/normal read suites do not opt in through HOST selection alone (offenders={host_offenders})",
    )


def check_bridge_default_negative() -> None:
    """Compile the P5 bridge probe without the guard and require private access rejection."""
    compiler = "g++"
    common = [
        compiler,
        "-std=c++17",
        "-Wall",
        "-Wextra",
        "-Werror",
        f"-I{ROOT / 'components/zehnder_comfoair_read'}",
        f"-I{ROOT / 'components/zehnder_comfoair_q'}",
        f"-I{ROOT / 'tests'}",
    ]
    executable = BUILD / "read_bridge_default_probe"
    command = [*common, str(ROOT / "tests/read_bridge_default_probe.cpp"), "-o", str(executable)]
    result = subprocess.run(command, check=False, capture_output=True, text=True)
    combined = result.stdout + result.stderr
    print(combined, end="" if combined.endswith("\n") else "\n", flush=True)
    check_contract(result.returncode != 0, "default non-opt-in P5 bridge build is rejected")
    errors = [line for line in combined.splitlines() if "error:" in line]
    check_contract(bool(errors), "default P5 bridge build reports compiler errors")
    check_contract(
        any("is private within this context" in line and ("store_" in line or "last_commit_id_" in line) for line in errors),
        "default P5 bridge build rejects private P5/P3 store access",
    )
    check_contract(not executable.exists(), "default P5 bridge negative probe produces no executable")


def check_bridge_opt_in() -> None:
    """Compile and run opted-in P5 bridge checks with two consistent TUs."""
    compiler = "g++"
    common = [
        compiler,
        "-std=c++17",
        "-Wall",
        "-Wextra",
        "-Werror",
        GUARD,
        f"-I{ROOT / 'components/zehnder_comfoair_read'}",
        f"-I{ROOT / 'components/zehnder_comfoair_q'}",
        f"-I{ROOT / 'tests'}",
    ]
    main_object = BUILD / "read_bridge_checks.o"
    peer_object = BUILD / "read_bridge_peer.o"
    executable = BUILD / "read_bridge_checks"
    run(
        "bridge-main-compile",
        [*common, "-c", str(ROOT / "tests/read_bridge_checks.cpp"), "-o", str(main_object)],
    )
    run(
        "bridge-peer-compile",
        [*common, "-c", str(ROOT / "tests/read_bridge_peer.cpp"), "-o", str(peer_object)],
    )
    run("bridge-link", [compiler, str(main_object), str(peer_object), "-o", str(executable)])
    run("bridge-execute", [str(executable)], 60)
    log = (BUILD / "bridge-execute.log").read_text(encoding="utf-8")
    check_contract("PASS: P5 privileged fixture bridge checks" in log and "FAIL:" not in log, "P5 bridge multi-TU checks pass")


def check_bridge_layout() -> None:
    """Compare ReportedStore layout in separate default and opted-in builds."""
    compiler = "g++"
    common = [
        compiler,
        "-std=c++17",
        "-Wall",
        "-Wextra",
        "-Werror",
        f"-I{ROOT / 'components/zehnder_comfoair_read'}",
        f"-I{ROOT / 'components/zehnder_comfoair_q'}",
    ]
    source = ROOT / "tests/read_bridge_layout_probe.cpp"
    default_exe = BUILD / "read_bridge_layout_default"
    opt_in_exe = BUILD / "read_bridge_layout_opt_in"
    run("bridge-layout-default-compile", [*common, str(source), "-o", str(default_exe)])
    run("bridge-layout-opt-in-compile", [*common, GUARD, str(source), "-o", str(opt_in_exe)])
    default = subprocess.run([str(default_exe)], check=True, capture_output=True, text=True).stdout
    opt_in = subprocess.run([str(opt_in_exe)], check=True, capture_output=True, text=True).stdout
    print("default P5 bridge layout probe:\n" + default, end="", flush=True)
    print("opt-in P5 bridge layout probe:\n" + opt_in, end="", flush=True)
    check_contract(bool(default.strip()), "default P5 bridge layout probe reports sizes/alignments")
    check_contract(default == opt_in, "opted-in P5 bridge guard adds no store layout/alignment/trait change")


def check_host_guard_flags(name: str) -> None:
    """Verify the declared guard reached every compile command of the test target."""
    compile_commands = BUILD / name / ".pioenvs" / name / "compile_commands.json"
    loaded: object = json.loads(compile_commands.read_text(encoding="utf-8"))
    if not isinstance(loaded, list):
        raise TypeError("compile_commands must be a list")
    commands: list[str] = []
    for item in loaded:
        if not isinstance(item, dict):
            raise TypeError("compile command entry must be an object")
        command = item.get("command")
        if not isinstance(command, str):
            raise TypeError("compile command must be a string")
        commands.append(command)
    check_contract(bool(commands), f"{name}: compile commands recorded")
    check_contract(
        all(GUARD in command for command in commands),
        f"{name}: whole-target guard flag present in every compile command ({len(commands)})",
    )


def compile_host(name: str, groups: list[dict[str, object]], lambda_code: str, *, expect_success: bool = True) -> Path:
    """Build one host fixture; normal successful fixtures also audit guard flags."""
    path = host_config(name, groups, lambda_code, guard=True)
    if expect_success:
        run(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", path])
        check_host_guard_flags(name)
        return BUILD / name / ".pioenvs" / name / "program"
    return path


def check_default_host_negative(groups: list[dict[str, object]], lambda_code: str) -> None:
    """Compile the real host fixture without the guard and require private access failure."""
    name = "term-default-neg"
    path = host_config(name, groups, lambda_code, guard=False)
    result = subprocess.run(
        [sys.executable, "-B", "-m", "esphome", "compile", path],
        check=False,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        timeout=900,
    )
    BUILD.mkdir(parents=True, exist_ok=True)
    (BUILD / (name + "-compile.log")).write_bytes(result.stdout)
    with (BUILD / "exits.jsonl").open("a", encoding="utf-8") as stream:
        stream.write(json.dumps({"label": name + "-compile", "argv": [name], "exit": result.returncode}) + "\n")
    combined = result.stdout.decode(errors="replace")
    print(name, result.returncode, flush=True)
    if result.returncode == 0:
        print(combined[-12000:], flush=True)
    check_contract(result.returncode != 0, "default (unguarded) terminal host fixture compile is rejected")
    error_lines = [line for line in combined.splitlines() if "error:" in line]
    print("\n".join(error_lines[:40]), flush=True)
    check_contract(
        any("is private within this context" in line and ("store_" in line or "last_commit_id_" in line) for line in error_lines),
        "default terminal host fixture compile rejects privileged P5/P3 store access",
    )
    program = BUILD / name / ".pioenvs" / name / "program"
    check_contract(not program.exists(), "default terminal host fixture produces no executable")


def execute_host(name: str, program: Path) -> None:
    """Execute one successful terminal host fixture and require PASS-only output."""
    run(name + "-execute", [program], 60)
    log = (BUILD / f"{name}-execute.log").read_text(encoding="utf-8")
    check_contract("PASS:" in log and "FAIL:" not in log, f"{name}: host terminal checks pass without FAIL lines")


def run_positive_exact_fit_a() -> None:
    """Real component: exact fit NODE-first at MAX-2, then MAX refusals."""
    name = "term-exact-a"
    groups = [pair_group(1, True), pair_group(2, False)]
    lambda_code = r"""
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      auto &readcore = *id(reader);
      check(bus.sent.empty() && bus.requests.empty(), "terminal exact-fit A has no startup TX");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == 0,
            "terminal exact-fit A fresh shared high-water is zero");
      check(ReadPrivilegedTestFixture::seed_component_store(readcore, UINT64_MAX - 2),
            "terminal exact-fit A seeds actual component shared store to MAX-2");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX - 2,
            "terminal exact-fit A observes shared high-water MAX-2");
      ZehnderComfoAirRead::Sample sample;
      check(!readcore.copy_reported(0, sample) && !readcore.copy_reported(1, sample) &&
            !readcore.copy_reported(2, sample) && !readcore.copy_reported(3, sample),
            "terminal exact-fit A starts absent");
      const auto start = bus.sent.size();
      check(readcore.request(0), "terminal exact-fit A NODE-first pair starts");
      check(bus.sent.size() == start + 2, "terminal exact-fit A request has two fragmented frames");
      const auto &f0 = bus.sent[start];
      const auto &f1 = bus.sent[start + 1];
      check(f0.can_data_length_code == 8 && f0.data[0] == 0x00 && f0.data[1] == 0x02 &&
            f0.data[2] == 0x02 && f0.data[3] == 0x01 && f0.data[4] == 0x01 &&
            f0.data[5] == 0x11 && f0.data[6] == 20 && f0.data[7] == 26,
            "terminal exact-fit A NODE-first request frame 0 literal bytes");
      check(f1.can_data_length_code == 4 && f1.data[0] == 0x81 && f1.data[1] == 0x01 &&
            f1.data[2] == 0x11 && f1.data[3] == 4 && f1.can_id == f0.can_id,
            "terminal exact-fit A NODE-first request frame 1 literal bytes");
      auto reply_id = response_id(f0.can_id) | (1u << 14);
      bus.receive_frame(reply_id, {0x00, 0x00, 'f', 'i', 't', 't', 'e', 'x'});
      check(!readcore.copy_reported(0, sample) && !readcore.copy_reported(1, sample),
            "terminal exact-fit A partial reply has no member sample");
      const auto before = millis();
      bus.receive_frame(reply_id, {0x81, 't', 0});
      const auto after = millis();
      ZehnderComfoAirRead::Sample node_sample;
      ZehnderComfoAirRead::Sample hmi_sample;
      check(readcore.copy_reported(0, node_sample) &&
            node_sample.source == ReadSource{1, 1, 1, 20} &&
            node_sample.representation == Representation::TEXT &&
            node_sample.length == 1 && node_sample.text_length == 0 &&
            node_sample.encoded[0] == 0 && node_sample.commit_id == UINT64_MAX - 1 &&
            node_sample.can_id == reply_id && node_sample.extended &&
            !node_sample.remote_transmission_request &&
            uint32_t(node_sample.received_ms - before) <= uint32_t(after - before),
            "terminal exact-fit A NODE gets exact empty TEXT bytes and MAX-1");
      check(readcore.copy_reported(1, hmi_sample) &&
            hmi_sample.source == ReadSource{1, 26, 1, 4} &&
            hmi_sample.representation == Representation::TEXT &&
            hmi_sample.length == 8 && hmi_sample.text_length == 7 &&
            hmi_sample.encoded[0] == 'f' && hmi_sample.encoded[1] == 'i' &&
            hmi_sample.encoded[2] == 't' && hmi_sample.encoded[3] == 't' &&
            hmi_sample.encoded[4] == 'e' && hmi_sample.encoded[5] == 'x' &&
            hmi_sample.encoded[6] == 't' && hmi_sample.encoded[7] == 0 &&
            hmi_sample.commit_id == UINT64_MAX && hmi_sample.can_id == reply_id &&
            hmi_sample.extended && !hmi_sample.remote_transmission_request &&
            hmi_sample.received_ms == node_sample.received_ms,
            "terminal exact-fit A HMI gets exact TEXT bytes and MAX");
      check(node_sample.commit_id != hmi_sample.commit_id,
            "terminal exact-fit A consumes distinct MAX-1 and MAX once");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX,
            "terminal exact-fit A shared high-water reaches MAX");
      RmiOutcome outcome;
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::OK &&
            outcome.kind == RmiRequestKind::MULTI_GET && outcome.origin == RmiOutcomeOrigin::NONE &&
            outcome.local_cause == RmiLocalCause::NONE &&
            outcome.received_ms == node_sample.received_ms &&
            uint32_t(outcome.completed_ms - before) <= uint32_t(after - before),
            "terminal exact-fit A whole-group OK outcome retains frame receipt/completion time");
      check(zehnder_read_test::callback_count == 2 &&
            zehnder_read_test::callback_indices[0] == 0 &&
            zehnder_read_test::callback_indices[1] == 1 &&
            zehnder_read_test::callback_ids[0] == UINT64_MAX - 1 &&
            zehnder_read_test::callback_ids[1] == UINT64_MAX,
            "terminal exact-fit A callbacks carry per-source MAX-1 and MAX ids");
      ZehnderComfoAirRead::Sample served;
      check(readcore.copy_for_serve(0, UINT64_MAX - 1, served) &&
            served.source == ReadSource{1, 1, 1, 20} &&
            readcore.copy_for_serve(1, UINT64_MAX, served) &&
            served.source == ReadSource{1, 26, 1, 4} &&
            !readcore.copy_for_serve(0, UINT64_MAX, served) &&
            !readcore.copy_for_serve(1, UINT64_MAX - 1, served),
            "terminal exact-fit A serving tokens stay source-partitioned");
      const auto node_snapshot = node_sample;
      const auto hmi_snapshot = hmi_sample;
      const auto seq1 = bus.sent.size();
      check(readcore.request(1), "terminal exact-fit A reverse-order group starts at MAX");
      check(bus.sent.size() == seq1 + 2, "terminal exact-fit A reverse request has two frames");
      const auto &r0 = bus.sent[seq1];
      const auto &r1 = bus.sent[seq1 + 1];
      check(r0.data[0] == 0x00 && r0.data[1] == 0x02 && r0.data[2] == 0x02 &&
            r0.data[3] == 0x1A && r0.data[4] == 0x01 && r0.data[5] == 0x11 &&
            r0.data[6] == 4 && r0.data[7] == 1 && r1.data[0] == 0x81 &&
            r1.data[1] == 0x01 && r1.data[2] == 0x11 && r1.data[3] == 20,
            "terminal exact-fit A reverse request literal frames");
      const auto reverse_reply = response_id(r0.can_id) | (1u << 14);
      const auto rb = millis();
      bus.receive_frame(reverse_reply, {0x00, 'n', 'e', 'w', 't', 'e', 'x', 't'});
      bus.receive_frame(reverse_reply, {0x81, 0x00, 0x00});
      const auto ra = millis();
      check(readcore.copy_outcome(1, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            outcome.remote_error_known == false && outcome.remote_error_code == 0 &&
            uint32_t(outcome.received_ms - rb) <= uint32_t(ra - rb) &&
            uint32_t(outcome.completed_ms - rb) <= uint32_t(ra - rb) &&
            uint32_t(outcome.completed_ms - outcome.received_ms) <= uint32_t(ra - rb),
            "terminal exact-fit A reverse refusal at MAX is local IDENTITY_EXHAUSTED with honest time");
      check(zehnder_read_test::callback_count == 2 &&
            !readcore.copy_reported(2, sample) && !readcore.copy_reported(3, sample),
            "terminal exact-fit A reverse refusal adds no callback/sample");
      check(readcore.copy_reported(0, sample) &&
            sample.commit_id == node_snapshot.commit_id && sample.value.raw == node_snapshot.value.raw &&
            sample.length == node_snapshot.length && sample.received_ms == node_snapshot.received_ms &&
            readcore.copy_reported(1, sample) && sample.commit_id == hmi_snapshot.commit_id &&
            sample.length == hmi_snapshot.length && sample.received_ms == hmi_snapshot.received_ms,
            "terminal exact-fit A reverse refusal preserves prior NODE-first snapshots");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX,
            "terminal exact-fit A reverse refusal leaves high-water MAX");
      check(readcore.copy_for_serve(0, UINT64_MAX - 1, served) &&
            readcore.copy_for_serve(1, UINT64_MAX, served),
            "terminal exact-fit A old serving tokens remain valid after refusal");
      const auto seq2 = bus.sent.size();
      check(readcore.request(0), "terminal exact-fit A repeated NODE-first request starts at MAX");
      check(bus.sent.size() == seq2 + 2, "terminal exact-fit A repeated request frames sent");
      const auto reply2 = response_id(bus.sent[seq2].can_id) | (1u << 14);
      bus.receive_frame(reply2, {0x00, 0x00, 'n', 'e', 'w', 't', 'e', 'x'});
      bus.receive_frame(reply2, {0x81, 't', 0});
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            zehnder_read_test::callback_count == 2 &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX,
            "terminal exact-fit A repeated MAX refusal stays local IDENTITY_EXHAUSTED without new callback");
      check(readcore.copy_reported(0, sample) &&
            sample.commit_id == node_snapshot.commit_id && sample.encoded == node_snapshot.encoded &&
            readcore.copy_reported(1, sample) && sample.commit_id == hmi_snapshot.commit_id &&
            sample.encoded == hmi_snapshot.encoded &&
            readcore.copy_for_serve(0, UINT64_MAX - 1, served) &&
            readcore.copy_for_serve(1, UINT64_MAX, served) &&
            !readcore.copy_for_serve(0, UINT64_MAX, served) &&
            !readcore.copy_for_serve(1, UINT64_MAX - 1, served),
            "terminal exact-fit A repeated MAX refusal preserves exact bytes/ids/tokens");
      const auto sent_before = bus.sent.size();
      readcore.loop();
      readcore.copy_reported(0, sample);
      readcore.copy_reported(1, sample);
      check(bus.sent.size() == sent_before && bus.requests.empty(), "terminal exact-fit A copies/loop emit no TX");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    """
    program = compile_host(name, groups, lambda_code)
    execute_host(name, program)


def run_positive_exact_fit_b() -> None:
    """Real component: exact fit HMI-first at MAX-2, then MAX refusals."""
    name = "term-exact-b"
    groups = [pair_group(1, False), pair_group(2, True)]
    lambda_code = r"""
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      auto &readcore = *id(reader);
      check(bus.sent.empty() && bus.requests.empty(), "terminal exact-fit B has no startup TX");
      check(ReadPrivilegedTestFixture::seed_component_store(readcore, UINT64_MAX - 2),
            "terminal exact-fit B seeds actual component shared store to MAX-2");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX - 2,
            "terminal exact-fit B observes shared high-water MAX-2");
      const auto start = bus.sent.size();
      check(readcore.request(0), "terminal exact-fit B HMI-first pair starts");
      check(bus.sent.size() == start + 2, "terminal exact-fit B request has two fragmented frames");
      const auto &f0 = bus.sent[start];
      const auto &f1 = bus.sent[start + 1];
      check(f0.can_data_length_code == 8 && f0.data[0] == 0x00 && f0.data[1] == 0x02 &&
            f0.data[2] == 0x02 && f0.data[3] == 0x1A && f0.data[4] == 0x01 &&
            f0.data[5] == 0x11 && f0.data[6] == 4 && f0.data[7] == 1 &&
            f1.can_data_length_code == 4 && f1.data[0] == 0x81 && f1.data[1] == 0x01 &&
            f1.data[2] == 0x11 && f1.data[3] == 20 && f1.can_id == f0.can_id,
            "terminal exact-fit B HMI-first request literal frames");
      const auto reply_id = response_id(f0.can_id) | (1u << 14);
      const auto before = millis();
      bus.receive_frame(reply_id, {0x00, 'f', 'i', 't', 't', 'e', 'x', 't'});
      bus.receive_frame(reply_id, {0x81, 0x00, 0x00});
      const auto after = millis();
      ZehnderComfoAirRead::Sample hmi_sample;
      ZehnderComfoAirRead::Sample node_sample;
      check(readcore.copy_reported(0, hmi_sample) &&
            hmi_sample.source == ReadSource{1, 26, 1, 4} &&
            hmi_sample.representation == Representation::TEXT &&
            hmi_sample.length == 8 && hmi_sample.text_length == 7 &&
            hmi_sample.encoded[0] == 'f' && hmi_sample.encoded[1] == 'i' &&
            hmi_sample.encoded[2] == 't' && hmi_sample.encoded[3] == 't' &&
            hmi_sample.encoded[4] == 'e' && hmi_sample.encoded[5] == 'x' &&
            hmi_sample.encoded[6] == 't' && hmi_sample.encoded[7] == 0 &&
            hmi_sample.commit_id == UINT64_MAX - 1 && hmi_sample.can_id == reply_id &&
            hmi_sample.extended && !hmi_sample.remote_transmission_request &&
            uint32_t(hmi_sample.received_ms - before) <= uint32_t(after - before),
            "terminal exact-fit B HMI gets exact TEXT bytes and MAX-1");
      check(readcore.copy_reported(1, node_sample) &&
            node_sample.source == ReadSource{1, 1, 1, 20} &&
            node_sample.representation == Representation::TEXT &&
            node_sample.length == 1 && node_sample.text_length == 0 &&
            node_sample.encoded[0] == 0 && node_sample.commit_id == UINT64_MAX &&
            node_sample.can_id == reply_id && node_sample.extended &&
            !node_sample.remote_transmission_request &&
            node_sample.received_ms == hmi_sample.received_ms,
            "terminal exact-fit B NODE gets exact empty TEXT bytes and MAX");
      check(hmi_sample.commit_id != node_sample.commit_id,
            "terminal exact-fit B consumes distinct MAX-1 and MAX once");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX,
            "terminal exact-fit B shared high-water reaches MAX");
      RmiOutcome outcome;
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::OK &&
            outcome.origin == RmiOutcomeOrigin::NONE && outcome.local_cause == RmiLocalCause::NONE &&
            outcome.received_ms == hmi_sample.received_ms &&
            uint32_t(outcome.completed_ms - before) <= uint32_t(after - before),
            "terminal exact-fit B whole-group OK outcome time");
      check(zehnder_read_test::callback_count == 2 &&
            zehnder_read_test::callback_indices[0] == 0 &&
            zehnder_read_test::callback_indices[1] == 1 &&
            zehnder_read_test::callback_ids[0] == UINT64_MAX - 1 &&
            zehnder_read_test::callback_ids[1] == UINT64_MAX,
            "terminal exact-fit B callbacks carry per-source HMI MAX-1 then NODE MAX");
      const auto hmi_snapshot = hmi_sample;
      const auto node_snapshot = node_sample;
      const auto seq1 = bus.sent.size();
      check(readcore.request(1), "terminal exact-fit B NODE-first group starts at MAX");
      check(bus.sent.size() == seq1 + 2, "terminal exact-fit B NODE-first request frames sent");
      const auto &g0 = bus.sent[seq1];
      const auto reply2 = response_id(g0.can_id) | (1u << 14);
      const auto rb = millis();
      bus.receive_frame(reply2, {0x00, 0x00, 'n', 'e', 'w', 't', 'e', 'x'});
      bus.receive_frame(reply2, {0x81, 't', 0});
      const auto ra = millis();
      check(readcore.copy_outcome(1, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            outcome.remote_error_known == false && outcome.remote_error_code == 0 &&
            uint32_t(outcome.received_ms - rb) <= uint32_t(ra - rb) &&
            uint32_t(outcome.completed_ms - rb) <= uint32_t(ra - rb) &&
            uint32_t(outcome.completed_ms - outcome.received_ms) <= uint32_t(ra - rb),
            "terminal exact-fit B NODE-first refusal at MAX is local IDENTITY_EXHAUSTED with honest time");
      ZehnderComfoAirRead::Sample sample;
      check(zehnder_read_test::callback_count == 2 &&
            !readcore.copy_reported(2, sample) && !readcore.copy_reported(3, sample) &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX,
            "terminal exact-fit B NODE-first refusal at MAX adds no callback/sample/high-water");
      check(readcore.copy_reported(0, sample) &&
            sample.commit_id == hmi_snapshot.commit_id && sample.encoded == hmi_snapshot.encoded &&
            readcore.copy_reported(1, sample) && sample.commit_id == node_snapshot.commit_id &&
            sample.encoded == node_snapshot.encoded,
            "terminal exact-fit B refusal preserves HMI-first last-good snapshots");
      ZehnderComfoAirRead::Sample served;
      check(readcore.copy_for_serve(0, UINT64_MAX - 1, served) &&
            served.source == ReadSource{1, 26, 1, 4} &&
            readcore.copy_for_serve(1, UINT64_MAX, served) &&
            served.source == ReadSource{1, 1, 1, 20} &&
            !readcore.copy_for_serve(0, UINT64_MAX, served) &&
            !readcore.copy_for_serve(1, UINT64_MAX - 1, served),
            "terminal exact-fit B old serving tokens remain valid and partitioned");
      const auto seq2 = bus.sent.size();
      check(readcore.request(0), "terminal exact-fit B repeated HMI-first request starts at MAX");
      check(bus.sent.size() == seq2 + 2, "terminal exact-fit B repeated request frames sent");
      const auto reply3 = response_id(bus.sent[seq2].can_id) | (1u << 14);
      bus.receive_frame(reply3, {0x00, 'n', 'e', 'w', 't', 'e', 'x', 't'});
      bus.receive_frame(reply3, {0x81, 0x00, 0x00});
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            zehnder_read_test::callback_count == 2 &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX,
            "terminal exact-fit B repeated MAX refusal stays local IDENTITY_EXHAUSTED without new callback");
      check(readcore.copy_reported(0, sample) &&
            sample.commit_id == hmi_snapshot.commit_id && sample.encoded == hmi_snapshot.encoded &&
            readcore.copy_reported(1, sample) && sample.commit_id == node_snapshot.commit_id &&
            sample.encoded == node_snapshot.encoded &&
            readcore.copy_for_serve(0, UINT64_MAX - 1, served) &&
            readcore.copy_for_serve(1, UINT64_MAX, served),
            "terminal exact-fit B repeated MAX refusal preserves exact bytes/ids/tokens");
      const auto sent_before = bus.sent.size();
      readcore.loop();
      check(bus.sent.size() == sent_before && bus.requests.empty(), "terminal exact-fit B copies/loop emit no TX");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    """
    program = compile_host(name, groups, lambda_code)
    execute_host(name, program)


def run_positive_single_cached() -> None:
    """Real component: one-cached-member groups consume one identity each."""
    name = "term-single"
    groups = [
        pair_group(1, True, node_cache=False),
        {"peer": 2, "operation": "multi_get", "properties": [hmi_member()]},
    ]
    lambda_code = r"""
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      auto &readcore = *id(reader);
      check(bus.sent.empty() && bus.requests.empty(), "terminal single-cached stage has no startup TX");
      check(ReadPrivilegedTestFixture::seed_component_store(readcore, UINT64_MAX - 2),
            "terminal single-cached stage seeds MAX-2");
      const auto start = bus.sent.size();
      check(readcore.request(0), "terminal single-cached mixed-cache grouped pair starts");
      check(bus.sent.size() == start + 2, "terminal single-cached pair request frames");
      const auto &f0 = bus.sent[start];
      const auto &f1 = bus.sent[start + 1];
      check(f0.data[0] == 0x00 && f0.data[1] == 0x02 && f0.data[2] == 0x02 &&
            f0.data[3] == 0x01 && f0.data[4] == 0x01 && f0.data[5] == 0x11 &&
            f0.data[6] == 20 && f0.data[7] == 26 && f1.data[0] == 0x81 &&
            f1.data[1] == 0x01 && f1.data[2] == 0x11 && f1.data[3] == 4,
            "terminal single-cached pair literal request frames");
      const auto reply_id = response_id(f0.can_id) | (1u << 14);
      const auto before = millis();
      bus.receive_frame(reply_id, {0x00, 0x00, 'o', 'l', 'd', 't', 'e', 'x'});
      bus.receive_frame(reply_id, {0x81, 't', 0});
      const auto after = millis();
      ZehnderComfoAirRead::Sample sample;
      check(!readcore.copy_reported(0, sample),
            "terminal single-cached pair cache-false NODE retains no sample");
      check(readcore.copy_reported(1, sample) &&
            sample.source == ReadSource{1, 26, 1, 4} &&
            sample.representation == Representation::TEXT &&
            sample.length == 8 && sample.text_length == 7 &&
            sample.encoded[0] == 'o' && sample.encoded[1] == 'l' &&
            sample.encoded[2] == 'd' && sample.encoded[3] == 't' &&
            sample.encoded[4] == 'e' && sample.encoded[5] == 'x' &&
            sample.encoded[6] == 't' && sample.encoded[7] == 0 &&
            sample.commit_id == UINT64_MAX - 1 && sample.can_id == reply_id &&
            sample.extended && !sample.remote_transmission_request &&
            uint32_t(sample.received_ms - before) <= uint32_t(after - before),
            "terminal single-cached pair cached HMI consumes only MAX-1");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX - 1,
            "terminal single-cached pair advances high-water by exactly one");
      check(zehnder_read_test::callback_count == 1 &&
            zehnder_read_test::callback_indices[0] == 1 &&
            zehnder_read_test::callback_ids[0] == UINT64_MAX - 1,
            "terminal single-cached pair calls back only cached exposed HMI with MAX-1");
      RmiOutcome outcome;
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::OK &&
            outcome.origin == RmiOutcomeOrigin::NONE && outcome.local_cause == RmiLocalCause::NONE &&
            outcome.received_ms == sample.received_ms &&
            uint32_t(outcome.completed_ms - before) <= uint32_t(after - before),
            "terminal single-cached pair OK outcome time");
      const auto hmi_snapshot = sample;
      const auto seq1 = bus.sent.size();
      check(readcore.request(1), "terminal single-cached HMI-only one-member group starts");
      check(bus.sent.size() == seq1 + 1, "terminal single-cached HMI-only request is one frame");
      const auto &single = bus.sent[seq1];
      check(single.can_data_length_code == 6 && single.data[0] == 0x02 &&
            single.data[1] == 0x01 && single.data[2] == 0x1A && single.data[3] == 0x01 &&
            single.data[4] == 0x11 && single.data[5] == 4,
            "terminal single-cached HMI-only literal request bytes");
      const auto single_reply = response_id(single.can_id);
      const auto b2 = millis();
      bus.receive_frame(single_reply, {'n', 'e', 'w', 't', 'e', 'x', 't', 0});
      const auto a2 = millis();
      ZehnderComfoAirRead::Sample hmi2;
      check(readcore.copy_reported(2, hmi2) &&
            hmi2.source == ReadSource{2, 26, 1, 4} &&
            hmi2.representation == Representation::TEXT &&
            hmi2.length == 8 && hmi2.text_length == 7 &&
            hmi2.encoded[0] == 'n' && hmi2.encoded[1] == 'e' &&
            hmi2.encoded[2] == 'w' && hmi2.encoded[3] == 't' &&
            hmi2.encoded[4] == 'e' && hmi2.encoded[5] == 'x' &&
            hmi2.encoded[6] == 't' && hmi2.encoded[7] == 0 &&
            hmi2.commit_id == UINT64_MAX && hmi2.can_id == single_reply &&
            hmi2.extended && !hmi2.remote_transmission_request &&
            uint32_t(hmi2.received_ms - b2) <= uint32_t(a2 - b2),
            "terminal single-cached HMI-only consumes only MAX");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX,
            "terminal single-cached one-member group advances high-water to MAX");
      check(zehnder_read_test::callback_count == 2 &&
            zehnder_read_test::callback_indices[1] == 2 &&
            zehnder_read_test::callback_ids[1] == UINT64_MAX,
            "terminal single-cached HMI-only callback carries MAX");
      check(readcore.copy_outcome(1, outcome) && outcome.status == RmiOutcomeStatus::OK &&
            outcome.origin == RmiOutcomeOrigin::NONE && outcome.local_cause == RmiLocalCause::NONE,
            "terminal single-cached HMI-only OK outcome");
      ZehnderComfoAirRead::Sample served;
      check(readcore.copy_for_serve(1, UINT64_MAX - 1, served) &&
            served.source == ReadSource{1, 26, 1, 4} &&
            readcore.copy_for_serve(2, UINT64_MAX, served) &&
            served.source == ReadSource{2, 26, 1, 4} &&
            !readcore.copy_for_serve(0, UINT64_MAX - 1, served),
            "terminal single-cached serving tokens stay source-partitioned");
      const auto seq2 = bus.sent.size();
      check(readcore.request(0), "terminal single-cached mixed pair repeated at MAX starts");
      check(bus.sent.size() == seq2 + 2, "terminal single-cached repeated pair frames sent");
      const auto next_reply = response_id(bus.sent[seq2].can_id) | (1u << 14);
      bus.receive_frame(next_reply, {0x00, 0x00, 'n', 'e', 'w', 't', 'e', 'x'});
      bus.receive_frame(next_reply, {0x81, 't', 0});
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            zehnder_read_test::callback_count == 2 &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX,
            "terminal single-cached mixed pair refusal at MAX is local IDENTITY_EXHAUSTED");
      check(!readcore.copy_reported(0, sample) &&
            readcore.copy_reported(1, sample) &&
            sample.commit_id == hmi_snapshot.commit_id && sample.encoded == hmi_snapshot.encoded &&
            readcore.copy_reported(2, sample) && sample.commit_id == UINT64_MAX,
            "terminal single-cached refusal preserves exact pair/one-member state");
      const auto seq3 = bus.sent.size();
      check(readcore.request(1), "terminal single-cached HMI-only repeated at MAX starts");
      check(bus.sent.size() == seq3 + 1, "terminal single-cached repeated HMI-only frame sent");
      bus.receive_frame(response_id(bus.sent[seq3].can_id), {'x', 'x', 'x', 'x', 'x', 'x', 'x', 0});
      check(readcore.copy_outcome(1, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            zehnder_read_test::callback_count == 2 &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX,
            "terminal single-cached repeated HMI-only MAX refusal local IDENTITY_EXHAUSTED");
      check(readcore.copy_reported(2, sample) &&
            sample.commit_id == UINT64_MAX && sample.encoded == hmi2.encoded &&
            readcore.copy_for_serve(1, UINT64_MAX - 1, served) &&
            readcore.copy_for_serve(2, UINT64_MAX, served),
            "terminal single-cached repeated refusals preserve exact bytes/ids/tokens");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    """
    program = compile_host(name, groups, lambda_code)
    execute_host(name, program)


def run_lastgood_rejection() -> None:
    """Real component: prior last-good MAX-1 rejection in both binding orders."""
    name = "term-lastgood"
    groups = [pair_group(1, True), pair_group(2, False)]
    lambda_code = r"""
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      auto &readcore = *id(reader);
      auto same_sample = [](const ZehnderComfoAirRead::Sample &a, const ZehnderComfoAirRead::Sample &b) {
        return a.present == b.present && a.source == b.source &&
               a.representation == b.representation && a.value.raw == b.value.raw &&
               a.value.is_signed == b.value.is_signed && a.text_length == b.text_length &&
               a.length == b.length && a.encoded == b.encoded && a.received_ms == b.received_ms &&
               a.can_id == b.can_id && a.extended == b.extended &&
               a.remote_transmission_request == b.remote_transmission_request &&
               a.commit_id == b.commit_id;
      };
      check(bus.sent.empty() && bus.requests.empty(), "terminal last-good stage has no startup TX");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == 0,
            "terminal last-good stage fresh shared high-water is zero");
      ZehnderComfoAirRead::Sample sample;
      check(!readcore.copy_reported(0, sample) && !readcore.copy_reported(1, sample) &&
            !readcore.copy_reported(2, sample) && !readcore.copy_reported(3, sample),
            "terminal last-good stage starts absent");
      const auto start0 = bus.sent.size();
      check(readcore.request(0), "terminal last-good NODE-first baseline starts");
      check(bus.sent.size() == start0 + 2, "terminal last-good NODE-first baseline frames sent");
      const auto reply0 = response_id(bus.sent[start0].can_id) | (1u << 14);
      const auto lgb0 = millis();
      bus.receive_frame(reply0, {0x00, 0x00, 'o', 'l', 'd', 't', 'e', 'x'});
      const auto lga0 = millis();
      bus.receive_frame(reply0, {0x81, 't', 0});
      const auto lga1 = millis();
      ZehnderComfoAirRead::Sample node1;
      ZehnderComfoAirRead::Sample hmi1;
      check(readcore.copy_reported(0, node1) &&
            node1.source == ReadSource{1, 1, 1, 20} &&
            node1.representation == Representation::TEXT && node1.length == 1 &&
            node1.text_length == 0 && node1.encoded[0] == 0 &&
            node1.commit_id == 1 && node1.can_id == reply0 && node1.extended &&
            !node1.remote_transmission_request &&
            uint32_t(node1.received_ms - lgb0) <= uint32_t(lga1 - lgb0),
            "terminal last-good NODE-first baseline NODE id1 exact empty TEXT");
      check(readcore.copy_reported(1, hmi1) &&
            hmi1.source == ReadSource{1, 26, 1, 4} &&
            hmi1.representation == Representation::TEXT && hmi1.length == 8 &&
            hmi1.text_length == 7 && hmi1.encoded[0] == 'o' && hmi1.encoded[1] == 'l' &&
            hmi1.encoded[2] == 'd' && hmi1.encoded[3] == 't' && hmi1.encoded[4] == 'e' &&
            hmi1.encoded[5] == 'x' && hmi1.encoded[6] == 't' && hmi1.encoded[7] == 0 &&
            hmi1.commit_id == 2 && hmi1.can_id == reply0 && hmi1.extended &&
            !hmi1.remote_transmission_request && hmi1.received_ms == node1.received_ms,
            "terminal last-good NODE-first baseline HMI id2 exact TEXT oldtext");
      check(node1.received_ms >= lgb0 && node1.received_ms <= lga1,
            "terminal last-good NODE-first reply receipt time honest");
      RmiOutcome outcome;
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::OK &&
            outcome.origin == RmiOutcomeOrigin::NONE && outcome.local_cause == RmiLocalCause::NONE,
            "terminal last-good NODE-first baseline OK outcome");
      check(zehnder_read_test::callback_count == 2 &&
            zehnder_read_test::callback_indices[0] == 0 &&
            zehnder_read_test::callback_indices[1] == 1 &&
            zehnder_read_test::callback_ids[0] == 1 &&
            zehnder_read_test::callback_ids[1] == 2,
            "terminal last-good baseline NODE-first callbacks ids 1 and 2");
      const auto node1_snapshot = node1;
      const auto hmi1_snapshot = hmi1;
      const auto start1 = bus.sent.size();
      check(readcore.request(1), "terminal last-good HMI-first baseline starts");
      check(bus.sent.size() == start1 + 2, "terminal last-good HMI-first baseline frames sent");
      const auto reply1 = response_id(bus.sent[start1].can_id) | (1u << 14);
      bus.receive_frame(reply1, {0x00, 'o', 'l', 'd', 't', 'e', 'x', 't'});
      const auto lgb1 = millis();
      bus.receive_frame(reply1, {0x81, 0x00, 0x00});
      const auto lga2 = millis();
      ZehnderComfoAirRead::Sample hmi2;
      ZehnderComfoAirRead::Sample node2;
      check(readcore.copy_reported(2, hmi2) &&
            hmi2.source == ReadSource{2, 26, 1, 4} &&
            hmi2.representation == Representation::TEXT && hmi2.length == 8 &&
            hmi2.text_length == 7 && hmi2.encoded[0] == 'o' && hmi2.encoded[1] == 'l' &&
            hmi2.encoded[2] == 'd' && hmi2.encoded[3] == 't' && hmi2.encoded[4] == 'e' &&
            hmi2.encoded[5] == 'x' && hmi2.encoded[6] == 't' && hmi2.encoded[7] == 0 &&
            hmi2.commit_id == 3 && hmi2.can_id == reply1 && hmi2.extended &&
            !hmi2.remote_transmission_request &&
            uint32_t(hmi2.received_ms - lgb1) <= uint32_t(lga2 - lgb1),
            "terminal last-good baseline HMI-first HMI peer2 id3 exact TEXT");
      check(readcore.copy_reported(3, node2) &&
            node2.source == ReadSource{2, 1, 1, 20} &&
            node2.representation == Representation::TEXT && node2.length == 1 &&
            node2.text_length == 0 && node2.encoded[0] == 0 && node2.commit_id == 4 &&
            node2.can_id == reply1 && node2.extended && !node2.remote_transmission_request &&
            node2.received_ms == hmi2.received_ms,
            "terminal last-good baseline HMI-first NODE peer2 id4 exact empty TEXT");
      check(zehnder_read_test::callback_count == 4 &&
            zehnder_read_test::callback_indices[2] == 2 &&
            zehnder_read_test::callback_indices[3] == 3 &&
            zehnder_read_test::callback_ids[2] == 3 &&
            zehnder_read_test::callback_ids[3] == 4,
            "terminal last-good baseline HMI-first callbacks ids 3 and 4");
      check(readcore.copy_outcome(1, outcome) && outcome.status == RmiOutcomeStatus::OK &&
            outcome.origin == RmiOutcomeOrigin::NONE && outcome.local_cause == RmiLocalCause::NONE &&
            uint32_t(outcome.completed_ms - lgb1) <= uint32_t(lga2 - lgb1),
            "terminal last-good baseline HMI-first OK outcome time");
      const auto hmi2_snapshot = hmi2;
      const auto node2_snapshot = node2;
      const auto hw_before = ReadPrivilegedTestFixture::component_store_high_water(readcore);
      check(hw_before == 4, "terminal last-good baseline high-water is four");
      check(ReadPrivilegedTestFixture::seed_component_store(readcore, UINT64_MAX - 1),
            "terminal last-good stage seeds shared high-water to MAX-1 above retained ids");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX - 1,
            "terminal last-good stage observes MAX-1");
      check(readcore.copy_reported(0, sample) && same_sample(sample, node1_snapshot) &&
            readcore.copy_reported(1, sample) && same_sample(sample, hmi1_snapshot) &&
            readcore.copy_reported(2, sample) && same_sample(sample, hmi2_snapshot) &&
            readcore.copy_reported(3, sample) && same_sample(sample, node2_snapshot),
            "terminal last-good seeding preserves complete owned snapshots/metadata/origin");
      ZehnderComfoAirRead::Sample served;
      check(readcore.copy_for_serve(0, 1, served) && same_sample(served, node1_snapshot) &&
            readcore.copy_for_serve(1, 2, served) && same_sample(served, hmi1_snapshot) &&
            readcore.copy_for_serve(2, 3, served) && same_sample(served, hmi2_snapshot) &&
            readcore.copy_for_serve(3, 4, served) && same_sample(served, node2_snapshot),
            "terminal last-good seeding preserves all old serving tokens/content");
      const auto rej_start = bus.sent.size();
      check(readcore.request(0), "terminal last-good NODE-first rejection request starts");
      check(bus.sent.size() == rej_start + 2, "terminal last-good NODE-first rejection frames sent");
      const auto rej_reply = response_id(bus.sent[rej_start].can_id) | (1u << 14);
      const auto rb0 = millis();
      bus.receive_frame(rej_reply, {0x00, 0x00, 'n', 'e', 'w', 't', 'e', 'x'});
      const auto rb_mid = millis();
      bus.receive_frame(rej_reply, {0x81, 't', 0});
      const auto ra0 = millis();
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            outcome.remote_error_known == false && outcome.remote_error_code == 0 &&
            uint32_t(outcome.received_ms - rb_mid) <= uint32_t(ra0 - rb_mid) &&
            uint32_t(outcome.completed_ms - rb_mid) <= uint32_t(ra0 - rb_mid) &&
            uint32_t(outcome.completed_ms - outcome.received_ms) <= uint32_t(ra0 - rb_mid),
            "terminal last-good NODE-first MAX-1 rejection is local IDENTITY_EXHAUSTED with honest receipt/completion time");
      check(zehnder_read_test::callback_count == 4 &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX - 1,
            "terminal last-good NODE-first rejection adds zero callbacks and leaves high-water MAX-1");
      check(readcore.copy_reported(0, sample) && same_sample(sample, node1_snapshot) &&
            readcore.copy_reported(1, sample) && same_sample(sample, hmi1_snapshot) &&
            readcore.copy_reported(2, sample) && same_sample(sample, hmi2_snapshot) &&
            readcore.copy_reported(3, sample) && same_sample(sample, node2_snapshot),
            "terminal last-good NODE-first rejection preserves every complete snapshot");
      check(readcore.copy_for_serve(0, 1, served) && same_sample(served, node1_snapshot) &&
            readcore.copy_for_serve(1, 2, served) && same_sample(served, hmi1_snapshot) &&
            readcore.copy_for_serve(2, 3, served) && same_sample(served, hmi2_snapshot) &&
            readcore.copy_for_serve(3, 4, served) && same_sample(served, node2_snapshot) &&
            !readcore.copy_for_serve(0, UINT64_MAX, served) &&
            !readcore.copy_for_serve(1, UINT64_MAX, served),
            "terminal last-good NODE-first rejection preserves old tokens and creates no new serving token");
      check(zehnder_read_test::callback_count == 4,
            "terminal last-good NODE-first rejection callback count remains four");
      const auto rej2_start = bus.sent.size();
      check(readcore.request(1), "terminal last-good HMI-first rejection request starts");
      check(bus.sent.size() == rej2_start + 2, "terminal last-good HMI-first rejection frames sent");
      const auto rej2_reply = response_id(bus.sent[rej2_start].can_id) | (1u << 14);
      const auto rb2 = millis();
      bus.receive_frame(rej2_reply, {0x00, 'n', 'e', 'w', 't', 'e', 'x', 't'});
      const auto rb2_mid = millis();
      bus.receive_frame(rej2_reply, {0x81, 0x00, 0x00});
      const auto ra2 = millis();
      check(readcore.copy_outcome(1, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            outcome.remote_error_known == false && outcome.remote_error_code == 0 &&
            uint32_t(outcome.received_ms - rb2_mid) <= uint32_t(ra2 - rb2_mid) &&
            uint32_t(outcome.completed_ms - rb2_mid) <= uint32_t(ra2 - rb2_mid) &&
            uint32_t(outcome.completed_ms - outcome.received_ms) <= uint32_t(ra2 - rb2_mid),
            "terminal last-good HMI-first MAX-1 rejection is local IDENTITY_EXHAUSTED with honest time");
      check(zehnder_read_test::callback_count == 4 &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX - 1,
            "terminal last-good HMI-first rejection adds zero callbacks and leaves high-water MAX-1");
      check(readcore.copy_reported(0, sample) && same_sample(sample, node1_snapshot) &&
            readcore.copy_reported(1, sample) && same_sample(sample, hmi1_snapshot) &&
            readcore.copy_reported(2, sample) && same_sample(sample, hmi2_snapshot) &&
            readcore.copy_reported(3, sample) && same_sample(sample, node2_snapshot),
            "terminal last-good HMI-first rejection preserves every complete snapshot");
      check(readcore.copy_for_serve(0, 1, served) && same_sample(served, node1_snapshot) &&
            readcore.copy_for_serve(1, 2, served) && same_sample(served, hmi1_snapshot) &&
            readcore.copy_for_serve(2, 3, served) && same_sample(served, hmi2_snapshot) &&
            readcore.copy_for_serve(3, 4, served) && same_sample(served, node2_snapshot) &&
            !readcore.copy_for_serve(2, UINT64_MAX, served) &&
            !readcore.copy_for_serve(3, UINT64_MAX, served),
            "terminal last-good HMI-first rejection preserves old tokens and creates no new serving token");
      const auto sent_before = bus.sent.size();
      readcore.loop();
      readcore.copy_reported(0, sample);
      readcore.copy_reported(1, sample);
      const auto sent_after = bus.sent.size();
      check(sent_after == sent_before && bus.requests.empty(), "terminal last-good refusals/copies/loop emit no TX");
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX - 1,
            "terminal last-good refusal outcome/high-water remain stable after loop");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    """
    program = compile_host(name, groups, lambda_code)
    execute_host(name, program)


def run_absent_rejection_and_max() -> None:
    """Real component: absent MAX-1 rejection in both orders and immediate MAX refusal."""
    name = "term-absent"
    groups = [pair_group(1, True), pair_group(2, False)]
    lambda_code = r"""
      using namespace zehnder_comfoair_q;
      using zehnder_read_test::response_id;
      using esphome::test_canbus::check;
      auto &bus = *id(test_bus);
      auto &readcore = *id(reader);
      check(bus.sent.empty() && bus.requests.empty(), "terminal absent-max stage has no startup TX");
      check(ReadPrivilegedTestFixture::seed_component_store(readcore, UINT64_MAX - 1),
            "terminal absent-max stage seeds actual component shared store to MAX-1");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX - 1,
            "terminal absent-max stage observes MAX-1");
      ZehnderComfoAirRead::Sample sample;
      check(!readcore.copy_reported(0, sample) && !readcore.copy_reported(1, sample) &&
            !readcore.copy_reported(2, sample) && !readcore.copy_reported(3, sample),
            "terminal absent-max stage starts and remains absent after seeding");
      const auto start0 = bus.sent.size();
      check(readcore.request(0), "terminal absent-max NODE-first rejection starts");
      check(bus.sent.size() == start0 + 2, "terminal absent-max NODE-first request frames sent");
      const auto &f0 = bus.sent[start0];
      const auto &f1 = bus.sent[start0 + 1];
      check(f0.can_data_length_code == 8 && f0.data[0] == 0x00 && f0.data[1] == 0x02 &&
            f0.data[2] == 0x02 && f0.data[3] == 0x01 && f0.data[4] == 0x01 &&
            f0.data[5] == 0x11 && f0.data[6] == 20 && f0.data[7] == 26 &&
            f1.can_data_length_code == 4 && f1.data[0] == 0x81 && f1.data[1] == 0x01 &&
            f1.data[2] == 0x11 && f1.data[3] == 4,
            "terminal absent-max NODE-first literal request frames");
      const auto reply0 = response_id(f0.can_id) | (1u << 14);
      const auto b0 = millis();
      bus.receive_frame(reply0, {0x00, 0x00, 'o', 'l', 'd', 't', 'e', 'x'});
      const auto b0_mid = millis();
      bus.receive_frame(reply0, {0x81, 't', 0});
      const auto a0 = millis();
      RmiOutcome outcome;
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.kind == RmiRequestKind::MULTI_GET && outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            outcome.remote_error_known == false && outcome.remote_error_code == 0 &&
            outcome.remote_error == RmiWireError::UNKNOWN_OPCODE &&
            uint32_t(outcome.received_ms - b0_mid) <= uint32_t(a0 - b0_mid) &&
            uint32_t(outcome.completed_ms - b0_mid) <= uint32_t(a0 - b0_mid) &&
            uint32_t(outcome.completed_ms - outcome.received_ms) <= uint32_t(a0 - b0_mid),
            "terminal absent-max NODE-first MAX-1 rejection whole group local IDENTITY_EXHAUSTED with honest time");
      check(zehnder_read_test::callback_count == 0 &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX - 1,
            "terminal absent-max NODE-first rejection adds zero callbacks and leaves high-water MAX-1");
      check(!readcore.copy_reported(0, sample) && !readcore.copy_reported(1, sample) &&
            !readcore.copy_reported(2, sample) && !readcore.copy_reported(3, sample),
            "terminal absent-max NODE-first rejection leaves every member explicitly absent");
      ZehnderComfoAirRead::Sample served;
      check(!readcore.copy_for_serve(0, UINT64_MAX, served) &&
            !readcore.copy_for_serve(1, UINT64_MAX, served),
            "terminal absent-max NODE-first rejection creates no serving token");
      const auto start1 = bus.sent.size();
      check(readcore.request(1), "terminal absent-max HMI-first rejection starts");
      check(bus.sent.size() == start1 + 2, "terminal absent-max HMI-first request frames sent");
      const auto &r0 = bus.sent[start1];
      const auto &r1 = bus.sent[start1 + 1];
      check(r0.can_data_length_code == 8 && r0.data[0] == 0x00 && r0.data[1] == 0x02 &&
            r0.data[2] == 0x02 && r0.data[3] == 0x1A && r0.data[4] == 0x01 &&
            r0.data[5] == 0x11 && r0.data[6] == 4 && r0.data[7] == 1 &&
            r1.can_data_length_code == 4 && r1.data[0] == 0x81 && r1.data[1] == 0x01 &&
            r1.data[2] == 0x11 && r1.data[3] == 20,
            "terminal absent-max HMI-first literal request frames");
      const auto reply1 = response_id(r0.can_id) | (1u << 14);
      const auto b1 = millis();
      bus.receive_frame(reply1, {0x00, 'o', 'l', 'd', 't', 'e', 'x', 't'});
      const auto b1_mid = millis();
      bus.receive_frame(reply1, {0x81, 0x00, 0x00});
      const auto a1 = millis();
      check(readcore.copy_outcome(1, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.kind == RmiRequestKind::MULTI_GET && outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            outcome.remote_error_known == false && outcome.remote_error_code == 0 &&
            uint32_t(outcome.received_ms - b1_mid) <= uint32_t(a1 - b1_mid) &&
            uint32_t(outcome.completed_ms - b1_mid) <= uint32_t(a1 - b1_mid) &&
            uint32_t(outcome.completed_ms - outcome.received_ms) <= uint32_t(a1 - b1_mid),
            "terminal absent-max HMI-first MAX-1 rejection whole group local IDENTITY_EXHAUSTED with honest time");
      check(zehnder_read_test::callback_count == 0 &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX - 1,
            "terminal absent-max HMI-first rejection adds zero callbacks and leaves high-water MAX-1");
      check(!readcore.copy_reported(0, sample) && !readcore.copy_reported(1, sample) &&
            !readcore.copy_reported(2, sample) && !readcore.copy_reported(3, sample),
            "terminal absent-max HMI-first rejection leaves every member explicitly absent");
      check(ReadPrivilegedTestFixture::seed_component_store(readcore, UINT64_MAX),
            "terminal absent-max stage raises shared high-water from MAX-1 to MAX");
      check(ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX,
            "terminal absent-max stage observes immediate refusal high-water MAX");
      const auto start2 = bus.sent.size();
      check(readcore.request(0), "terminal absent-max immediate MAX NODE-first request starts");
      check(bus.sent.size() == start2 + 2, "terminal absent-max immediate MAX NODE-first frames sent");
      const auto reply2 = response_id(bus.sent[start2].can_id) | (1u << 14);
      const auto b2 = millis();
      bus.receive_frame(reply2, {0x00, 0x00, 'n', 'e', 'w', 't', 'e', 'x'});
      const auto b2_mid = millis();
      bus.receive_frame(reply2, {0x81, 't', 0});
      const auto a2 = millis();
      check(readcore.copy_outcome(0, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            uint32_t(outcome.received_ms - b2_mid) <= uint32_t(a2 - b2_mid) &&
            uint32_t(outcome.completed_ms - b2_mid) <= uint32_t(a2 - b2_mid),
            "terminal absent-max immediate MAX NODE-first refusal local IDENTITY_EXHAUSTED");
      check(zehnder_read_test::callback_count == 0 &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX &&
            !readcore.copy_reported(0, sample) && !readcore.copy_reported(1, sample),
            "terminal absent-max immediate MAX NODE-first refusal leaves absent/high-water/callbacks unchanged");
      const auto start3 = bus.sent.size();
      check(readcore.request(1), "terminal absent-max immediate MAX HMI-first request starts");
      check(bus.sent.size() == start3 + 2, "terminal absent-max immediate MAX HMI-first frames sent");
      const auto reply3 = response_id(bus.sent[start3].can_id) | (1u << 14);
      bus.receive_frame(reply3, {0x00, 'n', 'e', 'w', 't', 'e', 'x', 't'});
      bus.receive_frame(reply3, {0x81, 0x00, 0x00});
      check(readcore.copy_outcome(1, outcome) && outcome.status == RmiOutcomeStatus::ERROR &&
            outcome.origin == RmiOutcomeOrigin::LOCAL &&
            outcome.local_cause == RmiLocalCause::IDENTITY_EXHAUSTED &&
            zehnder_read_test::callback_count == 0 &&
            ReadPrivilegedTestFixture::component_store_high_water(readcore) == UINT64_MAX &&
            !readcore.copy_reported(2, sample) && !readcore.copy_reported(3, sample),
            "terminal absent-max immediate MAX HMI-first refusal leaves absent/high-water/callbacks unchanged");
      const auto sent_before = bus.sent.size();
      readcore.loop();
      readcore.copy_reported(0, sample);
      readcore.copy_reported(1, sample);
      check(bus.sent.size() == sent_before && bus.requests.empty(), "terminal absent-max refusals/copies/loop emit no TX");
      std::exit(esphome::test_canbus::failures ? 1 : 0);
    """
    program = compile_host(name, groups, lambda_code)
    execute_host(name, program)


def main() -> None:
    """Run P5 bridge default/opt-in/layout checks and ordered terminal host stages."""
    BUILD.mkdir(parents=True, exist_ok=True)
    check_guard_absent_from_non_seam_inputs()
    check_bridge_default_negative()
    check_bridge_opt_in()
    check_bridge_layout()
    sample_groups = [pair_group(1, True), pair_group(2, False)]
    check_default_host_negative(
        sample_groups,
        r"""
      using namespace zehnder_comfoair_q;
      auto &readcore = *id(reader);
      ReadPrivilegedTestFixture::seed_component_store(readcore, UINT64_MAX - 1);
      std::exit(0);
    """,
    )
    run_positive_exact_fit_a()
    run_positive_exact_fit_b()
    run_positive_single_cached()
    run_lastgood_rejection()
    run_absent_rejection_and_max()
    print("PASS: P5 terminal read seam checks", flush=True)


if __name__ == "__main__":
    main()
