"""Real delayed on_pdo/entity-callback duration serving lifetime regression.

The rejected r2 reproducer read the borrowed sample after ``raw->publish_state``
let an external raw-state callback commit value2 into the same slot, so the
original token1/value1 invocation published raw1/text2s. This regression requires
each invocation to derive both outputs from its validated event sample while the
exact latest raw store retains value2/new token and no TX is emitted.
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
BUILD = ROOT / "tests/.esphome" / f"duration-reentry-{MODE}"
BUILD.mkdir(parents=True, exist_ok=True)

start = r"""
    using esphome::test_canbus::check;
    id(duration_raw).add_on_raw_state_callback([](float) {
      static bool injected = false;
      if (injected) return;
      injected = true;
      check(id(comfoair).receive_pdo(81,{2,0,0,0},zehnder_comfoair_q::make_pdo_can_id(81,2,1),true,false)==zehnder_comfoair_q::PdoReceiveResult::STORED,
        "outside synchronous dispatch an external raw callback may commit a new source frame");
      const auto *latest=id(comfoair).get_raw_state({81,true,0,0});
      check(latest && latest->value.raw==2 && latest->identity.group==2 && latest->identity.node==1,
            "callback-committed replacement is stored exactly with its actual non-bit0 group provenance");
      if (latest) injected_commit_id=latest->commit_id;
    });
    id(test_bus).receive(81,std::vector<uint8_t>{1,0,0,0});
"""

body = r"""
    using namespace zehnder_comfoair_q;
    using esphome::test_canbus::check;
    auto &core=*id(comfoair);
    const StateIdentity key{81,true,0,0};
    const auto *event=core.sample_for_serve(key,received_ms,commit_id);
    check(event && event->commit_id==commit_id && event->identity.node==1 &&
          event->identity.group==(event->value.raw==1 ? 1 : 2),
      "delayed event token remains current with its exact original provenance when its duration invocation begins");
    if (!event) return;
    const auto original=*event;
    if (first_event_token==0) first_event_token=original.commit_id;
    check(serve_pdo_duration(&core,id(duration_raw),id(duration_text),key,original.received_ms,original.commit_id),
      "delayed current event serves a duration adapter result");
    std::printf("DURATION event_token=%llu event_value=%llu raw=%g text=%s latest_token=%llu latest_value=%llu\n",
      (unsigned long long)original.commit_id,(unsigned long long)original.value.raw,
      id(duration_raw).state,id(duration_text).state.c_str(),
      (unsigned long long)core.get_raw_state(key)->commit_id,
      (unsigned long long)core.get_raw_state(key)->value.raw);
    check(id(duration_raw).state==float(original.value.raw),
      "raw presentation derives from its validated event sample, not a later overwrite");
    check(id(duration_text).state==ZehnderComfoAirQ::seconds_to_human_readable(original.value.raw),
      "formatted presentation derives from the same validated event sample");
    const auto *latest=core.get_raw_state(key);
    check(latest && latest->value.raw==2 && latest->identity.group==2 && latest->identity.node==1 &&
          latest->commit_id==injected_commit_id && injected_commit_id!=0,
      "exact latest raw store retains the callback-committed value2, non-bit0 group and new token");
    check(id(test_bus).sent.empty() && id(test_bus).requests.empty(),
      "delayed duration reentry and serving send no TX");
    if (original.value.raw==1) {
      ++old_event_served;
      check(injected_commit_id>original.commit_id && latest->commit_id!=original.commit_id,
        "original value1 invocation ran after the external callback committed a new token");
      if (id(duration_text).state=="1s") ++old_text_1s;
      check(id(duration_text).state=="1s",
        "original value1 invocation keeps formatted output at 1s, not the replacement 2s");
    }
"""

finish = r"""
    using esphome::test_canbus::check;
    check(old_event_served==1 && old_text_1s==1,
          "one original value1 event served old raw1/text1s across the callback");
    check(first_event_token!=0 && injected_commit_id>first_event_token,
          "external callback committed exactly a new later token");
    check(id(test_bus).sent.empty() && id(test_bus).requests.empty(),
          "delayed duration reentry has no TX at completion");
    std::exit(esphome::test_canbus::failures?1:0);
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


def run() -> None:
    """Build and execute the delayed duration reentry regression."""
    name = "duration-reentry-" + MODE
    config = {
        "esphome": {
            "name": name,
            "build_path": str(BUILD / name),
            "includes": [str(ROOT / "tests/duration_reentry_checks.h")],
            "on_boot": [{"priority": -100, "then": [{"lambda": start}, {"delay": "20ms"}, {"lambda": finish}]}],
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
            "pdo_selection": [{"endpoint": 81, "receive": "wildcard", "cache": True, "expose": True}],
            "on_pdo": [{"then": [{"delay": "5ms"}, {"lambda": body}]}],
        },
        "sensor": [{"platform": "template", "id": "duration_raw", "update_interval": "never"}],
        "text_sensor": [{"platform": "template", "id": "duration_text"}],
    }
    if MODE == "asan":
        config["esphome"]["build_flags"] = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    if MODE == "bounds":
        config["esphome"]["build_flags"] = ["-fsanitize=bounds", "-fno-sanitize-recover=all", "-D_GLIBCXX_ASSERTIONS"]
    path = BUILD / (name + ".yaml")
    path.write_text(yaml.safe_dump(config, sort_keys=False))
    command(name + "-compile", [sys.executable, "-B", "-m", "esphome", "compile", str(path)])
    emitted = BUILD / name / "src/esphome/components/zehnder_comfoair_q/pdo_serving.h"
    assert emitted.read_bytes() == (ROOT / "components/zehnder_comfoair_q/pdo_serving.h").read_bytes(), (
        "emitted header differs from final source"
    )
    command(name + "-execute", [str(BUILD / name / ".pioenvs" / name / "program")])


if __name__ == "__main__":
    run()
