"""Real ESPHome raw/optional-serving commit identity and reentrancy regressions."""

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
BUILD = ROOT / "tests/.esphome" / ("commit-events-" + MODE)
BUILD.mkdir(parents=True, exist_ok=True)

first = r"""
    using namespace zehnder_comfoair_q;
    using esphome::test_canbus::check;
    auto &core=*id(comfoair);
    const StateIdentity key{endpoint,selection_any_node,selection_node,0};
    const auto *borrowed=core.sample_for_serve(key,received_ms,commit_id);
    check(borrowed && borrowed->commit_id==commit_id && borrowed->identity.node==sample_node &&
          borrowed->identity.group==sample_group,
          "first callback reads the original exact event commit");
    if (!borrowed) return;
    const auto snapshot=*borrowed;
    if (outer_token==0) {
      outer_token=commit_id;
      dispatch_token=commit_id; dispatch_value=snapshot.value.raw;
      dispatch_node=sample_node; dispatch_group=sample_group; dispatch_time=received_ms;
    }
    if (nested_injected && nested_token==0 && commit_id==outer_token+1)
      nested_token=commit_id;
    if (commit_id==outer_token && !nested_injected) {
      nested_injected=true;
      const auto nested_result=core.receive_pdo(endpoint,{91,0,0,0,0,0,0,0},make_pdo_can_id(endpoint,2,2),true,false);
      check(nested_result==PdoReceiveResult::STORED,
            "nested receive during synchronous callback stores its frame");
      const auto *latest=core.get_raw_state(key);
      check(latest && latest->value.raw==91 && latest->identity.node==2 && latest->identity.group==2 &&
            latest->commit_id==commit_id+1,
            "nested receive advances the exact store with the next commit identity");
      nested_token=latest ? latest->commit_id : 0;
      check(borrowed==core.sample_for_serve(key,received_ms,commit_id) &&
            borrowed->commit_id==snapshot.commit_id && borrowed->value.raw==snapshot.value.raw &&
            borrowed->received_ms==snapshot.received_ms && borrowed->identity.node==snapshot.identity.node &&
            borrowed->identity.group==snapshot.identity.group && borrowed->origin.can_id==snapshot.origin.can_id &&
            borrowed->encoded[0]==snapshot.encoded[0],
            "outer callback event snapshot stays owned and unchanged across nested receive");
      check(core.receive_pdo(endpoint,{1},make_pdo_can_id(endpoint,1,1),true,false)==PdoReceiveResult::REJECTED_FRAME,
            "nested malformed frame is rejected without consuming an identity");
      check(core.receive_pdo(210,{1},make_pdo_can_id(210,1,1),true,false)==PdoReceiveResult::ADMITTED_NOT_CACHED,
            "nested receive-only frame produces no stored event");
      check(core.receive_pdo(82,{1,0,0,0},make_pdo_can_id(82,1,1),true,false)==PdoReceiveResult::IGNORED_UNSELECTED,
            "nested unselected frame produces no stored event");
      check(core.get_raw_state(key)->commit_id==latest->commit_id,
            "nested rejected receive-only and unselected frames consume no commit identities");
      check(borrowed==core.sample_for_serve(key,received_ms,commit_id) &&
            borrowed->value.raw==snapshot.value.raw && borrowed->commit_id==snapshot.commit_id,
            "outer callback snapshot is still intact after rejected nested frames");
    }
    ++first_callbacks; ++synchronous_callbacks;
"""
later = r"""
    using esphome::test_canbus::check;
    const auto *sample=id(comfoair).sample_for_serve({endpoint,selection_any_node,selection_node,0},received_ms,commit_id);
    check(sample && sample->commit_id==commit_id && sample->identity.node==sample_node &&
          sample->identity.group==sample_group,
          "second and later callbacks observe their own event's owned exact sample");
    if (outer_token!=0 && commit_id==outer_token) {
      check(sample && sample->value.raw==dispatch_value && received_ms==dispatch_time &&
            sample_node==dispatch_node && sample_group==dispatch_group,
            "outer callbacks retain the original outer value source time and identity after nested receive");
      ++outer_later_callbacks;
    }
    if (nested_token!=0 && commit_id==nested_token) {
      check(sample && sample->value.raw==91 && sample_node==2 && sample_group==2,
            "nested event callbacks serve the nested event sample");
      ++nested_later_callbacks;
    }
    ++synchronous_callbacks;
"""
delayed = r"""
    using esphome::test_canbus::check;
    const zehnder_comfoair_q::StateIdentity key{endpoint,selection_any_node,selection_node,0};
    const auto *current=id(comfoair).get_raw_state(key);
    const auto *event=id(comfoair).sample_for_serve(key,received_ms,commit_id);
    if (current && current->commit_id==commit_id) {
      check(event==current,"delayed current event resolves only its exact retained commit");
      ++delayed_current_events;
    } else {
      check(event==nullptr,"actual delayed automation rejects a replaced event token");
      ++delayed_stale_events;
    }
"""
checks = r"""
    using namespace zehnder_comfoair_q;
    using esphome::test_canbus::check;
    auto &core=*id(comfoair);
    auto &bus=*id(test_bus);
    const StateIdentity key{230,true,0,0};
    check(!core.get_raw_state(key),"absent state before real physical CAN receive");
    check(!core.sample_for_serve(key,0,0),"zero commit identity never resolves a sample");
    check(!core.add_pdo_commit_callback(+[](void *,uint16_t,bool,uint8_t,uint8_t,uint8_t,uint32_t,uint64_t){},nullptr),
          "post-setup callback registration stays bounded and closed");
    bus.receive(230,std::vector<uint8_t>{1,0,0,0,0,0,0,0});
    check(first_callbacks==2 && synchronous_callbacks==6 && outer_later_callbacks==2 && nested_later_callbacks==2,
          "one physical frame plus its nested callback receive produce three callbacks each");
    const auto original=*core.get_raw_state(key);
    check(original.commit_id==outer_token+1 && original.identity.node==2 && original.identity.group==2 &&
          original.value.raw==91,"nested receive replaces the exact store while outer event keeps its own snapshot");
    check(!core.sample_for_serve(key,dispatch_time,dispatch_token),
          "old outer event token cannot serve after dispatch ends");
    check(!core.sample_for_serve({230,false,1,0},original.received_ms,original.commit_id),
          "event token cannot bypass configured selector identity");
    check(!core.sample_for_serve({81,true,0,0},original.received_ms,original.commit_id),
          "event token cannot select another endpoint");
    bus.receive(230,std::vector<uint8_t>{1});
    check(core.get_raw_state(key)->commit_id==original.commit_id && first_callbacks==2,
          "malformed frame neither consumes token nor notifies");
    bus.receive(210,1);
    check(!core.get_raw_state({210,true,0,0}) && first_callbacks==2,"receive-only produces no stored event");
    bus.receive(82,std::vector<uint8_t>{1,0,0,0});
    check(!core.get_raw_state({82,true,0,0}),"unselected endpoint remains absent");
    bool same_ms=false;
    for (unsigned attempt=0;attempt<64 && !same_ms;++attempt) {
      core.receive_pdo(230,{3,0,0,0,0,0,0,0},make_pdo_can_id(230,1,1),true,false);
      const auto previous=*core.get_raw_state(key);
      core.receive_pdo(230,{4,0,0,0,0,0,0,0},make_pdo_can_id(230,1,1),true,false);
      const auto current=*core.get_raw_state(key);
      check(current.commit_id>previous.commit_id && current.value.raw==4,
            "sequential same-source frames have distinct increasing exact commit identities");
      check(!core.sample_for_serve(key,previous.received_ms,previous.commit_id),
            "previous event cannot serve its replacement even before any delay");
      if (current.received_ms==previous.received_ms) {
        same_ms=true; stale_commit_id=previous.commit_id; stale_received_ms=previous.received_ms;
        check(current.identity.node==previous.identity.node && current.identity.group==previous.identity.group &&
              current.value.raw!=previous.value.raw,
              "actual sequential SAME-millisecond SAME-source different-value alias is exercised");
        std::printf("SAME_MS time=%u old_commit=%llu new_commit=%llu source=%u\n",unsigned(current.received_ms),
          (unsigned long long)previous.commit_id,(unsigned long long)current.commit_id,unsigned(current.identity.node));
      }
    }
    check(same_ms,"bounded real host test observes the required same-millisecond pair");
    const auto before_cross=*core.get_raw_state(key);
    check(core.receive_pdo(230,{5,0,0,0,0,0,0,0},make_pdo_can_id(230,0x80,2),true,false)==PdoReceiveResult::STORED,
          "normal sequential cross-node frame remains admitted");
    const auto cross=*core.get_raw_state(key);
    check(cross.identity.node==2 && cross.identity.group==0x80 && cross.commit_id>before_cross.commit_id,
          "cross-node wildcard replacement retains actual provenance and a fresh token");
    check(!core.sample_for_serve(key,before_cross.received_ms,before_cross.commit_id),
          "cross-node stale event cannot resolve replacement");
    check(synchronous_callbacks==3*first_callbacks,
          "nested receive and sequential telemetry produce exactly three synchronous callbacks per event");
    check(bus.sent.empty() && bus.requests.empty(),
          "nested receive raw callbacks and sequential telemetry emit no TX");
"""
serving = r"""
    const zehnder_comfoair_q::StateIdentity key{endpoint,selection_any_node,selection_node,0};
    zehnder_comfoair_q::serve_pdo_sensor(id(comfoair),id(presentation),key,received_ms,commit_id);
    zehnder_comfoair_q::serve_pdo_text(id(comfoair),id(exact),key,received_ms,commit_id);
"""
serving_checks = r"""
    using esphome::test_canbus::check;
    const auto current=*id(comfoair).get_raw_state(key);
    check(id(presentation).state==15 && id(exact).state=="5" && current.value.raw==5,
          "optional stored-only serving uses original events and external filter leaves raw unchanged");
    const auto display=id(exact).state;
    check(!zehnder_comfoair_q::serve_pdo_text(id(comfoair),id(exact),key,stale_received_ms,stale_commit_id) &&
          id(exact).state==display,"same-ms stale event cannot publish the latest value through optional adapter");
"""
finish = r"""
    using esphome::test_canbus::check;
    check(delayed_stale_events>0 && delayed_current_events==1,
          "actual delayed automations distinguish stale and current exact identities");
    check(!id(comfoair).sample_for_serve({230,true,0,0},stale_received_ms,stale_commit_id),
          "saved asynchronous same-ms old event remains rejected after delay");
    check(id(test_bus).sent.empty() && id(test_bus).requests.empty(),
          "delayed raw event access produces no TX");
    std::exit(esphome::test_canbus::failures ? EXIT_FAILURE : EXIT_SUCCESS);
"""
registration_bounds = r"""
    using esphome::test_canbus::check;
    check(ZEHNDER_PDO_COMMIT_CALLBACK_CAPACITY==4,
          "generated callback budget exactly matches four configured event producers");
    check(!id(comfoair).add_pdo_commit_callback(nullptr,nullptr),
          "null callback rejected before component setup");
    check(!id(comfoair).add_pdo_commit_callback(+[](void *,uint16_t,bool,uint8_t,uint8_t,uint8_t,uint32_t,uint64_t){},nullptr),
          "configured callback capacity rejects a fifth callback before setup");
"""


def command(label: str, args: Sequence[str]) -> None:
    """Execute one bounded subprocess check and retain its log."""
    original = label
    attempt = 1
    while (BUILD / (label + ".log")).exists():
        attempt += 1
        label = original + "-attempt" + str(attempt)
    with (BUILD / (label + ".log")).open("w") as stream:
        result = subprocess.run(args, check=False, stdout=stream, stderr=subprocess.STDOUT, timeout=300)
    with (BUILD / "exits.jsonl").open("a") as log:
        log.write(json.dumps({"label": label, "command": args, "exit": result.returncode}) + "\n")
    print(label, result.returncode, flush=True)
    if result.returncode:
        print((BUILD / (label + ".log")).read_text()[-8000:])
        raise SystemExit(result.returncode)


def run(optional: bool) -> None:
    """Build and execute raw-only and optional-serving host configurations."""
    name = "commit-" + MODE + ("-serving" if optional else "-raw")
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "includes": [str(ROOT / "tests/commit_event_checks.h")],
            "on_boot": [
                {"priority": 1000, "then": [{"lambda": registration_bounds}]},
                {
                    "priority": -100,
                    "then": [{"lambda": checks + (serving_checks if optional else "")}, {"delay": "30ms"}, {"lambda": finish}],
                },
            ],
        },
        "host": {},
        "logger": {"level": "NONE"},
        "external_components": [
            {"source": {"type": "local", "path": str(ROOT / "components")}},
            {"source": {"type": "local", "path": str(ROOT / "tests/components")}},
        ],
        "canbus": [{"platform": "test_canbus", "id": "test_bus", "can_id": 0, "bit_rate": "50kbps"}],
        "zehnder_comfoair_q": {
            "id": "comfoair",
            "canbus_id": "test_bus",
            "request_ids": [],
            "request_interval": "never",
            "pdo_selection": [
                {"endpoint": 230, "receive": "wildcard", "cache": True, "expose": True},
                {"endpoint": 81, "receive": "wildcard", "cache": True, "expose": True},
                {"endpoint": 210, "receive": "wildcard", "cache": False, "expose": False},
            ],
            "on_pdo": [
                {"then": [{"lambda": first}]},
                {"then": [{"lambda": later + (serving if optional else "")}]},
                {"then": [{"lambda": later}]},
                {"then": [{"delay": "5ms"}, {"lambda": delayed}]},
            ],
        },
    }
    if optional:
        config["sensor"] = [
            {"platform": "template", "id": "presentation", "update_interval": "never", "filters": [{"lambda": "return x * 3;"}]}
        ]
        config["text_sensor"] = [{"platform": "template", "id": "exact"}]
    if MODE == "asan":
        config["esphome"]["build_flags"] = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    if MODE == "bounds":
        config["esphome"]["build_flags"] = ["-fsanitize=bounds", "-fno-sanitize-recover=all", "-D_GLIBCXX_ASSERTIONS"]
    path = BUILD / (name + ".yaml")
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    command(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", str(path)])
    defines = (BUILD / name / "src/esphome/core/defines.h").read_text()
    if not optional:
        assert "#define USE_SENSOR" not in defines and "#define USE_TEXT_SENSOR" not in defines
    command(name + "-execute", [str(BUILD / name / ".pioenvs" / name / "program")])


if __name__ == "__main__":
    run(False)
    run(True)
