"""PDO-only census, selection axes and actual ESPHome schema checks."""

from __future__ import annotations

import copy
import importlib.util
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
COMPONENT = ROOT / "components/zehnder_comfoair_q"
spec = importlib.util.spec_from_file_location("pdo_selection_test_compiler", COMPONENT / "selection_codegen.py")
if spec is None or spec.loader is None:
    raise RuntimeError("could not load selection_codegen.py")
compiler = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = compiler
spec.loader.exec_module(compiler)
checks = 0


def check(condition: bool) -> None:
    """Record one assertion and fail immediately on violation."""
    global checks
    checks += 1
    assert condition


def rejected(entries: object, documents: object | None = None) -> None:
    """Assert that the selector compiler rejects an invalid input."""
    try:
        compiler.compile_pdo_selections(entries, documents)
    except compiler.PdoSelectionError:
        check(True)
    else:
        raise AssertionError(f"not rejected: {entries}")


def main() -> None:
    """Run census, selection, mutation and real ESPHome schema checks."""
    documents = json.loads((COMPONENT / "pdo_definitions.json").read_text())
    check(set(documents) == {"common", "comfoair", "comfocool", "comfofond", "comfohood"})
    rows = [r for d in documents.values() for r in d["pdo_definitions"]]
    check(len(rows) == 180)
    check(sum(r["registration"] == "registered" for r in rows) == 174)
    check(sum("receive" in r["bridge_roles"] for r in rows) == 150)
    check(sum(r["bridge_roles"] == ["input"] for r in rows) == 24)
    check(sum(r["registration"] == "not-registered" for r in rows) == 6)
    check(sum(r["conditional"] for r in rows) == 5)

    # The complete projected safety field must match the pinned safety
    # classification fixture.
    authority = json.loads((ROOT / "tests/fixtures/pdo_census_safety_authority.json").read_text())
    check(set(authority["rows"]) == {str(row["id"]) for row in rows})
    check(all(row["safety"] == authority["rows"][str(row["id"])] for row in rows))
    scoped_safety = {17, 97, 98, 115, 116, 144, 145, 222, 305, 306} | set(range(1281, 1289)) | set(range(1297, 1305))
    check({row["id"] for row in rows if row["safety"] == "read-only-proven-in-stated-scope"} == scoped_safety)
    check(not any(row["safety"] == "read-only" for row in rows))

    # Exact established input-only conditions/unknowns are projected
    # without turning them into P4 receive obligations (P7 owns input admission).
    for bit, row in enumerate(row for row in rows if 1024 <= row["id"] <= 1031):
        check(row["id"] == 1024 + bit)
        check(row["bridge_roles"] == ["input"])
        fact = row["condition_fact"]
        expected = (
            f"conditional per-group RPDO; message mapping depends on runtime group bit {bit}; "
            f"exact group set and multiplicity unresolved; periodic outbound RTR poll with peer count > {bit} "
            f"(clamped 8) and DLC == 2; P7 input admission owns execution"
        )
        check(fact == expected)
    comfocool_rows = {row["id"]: row for row in rows if row["id"] in {784, 785, 801, 802, 803}}
    check(set(comfocool_rows) == {784, 785, 801, 802, 803})
    check(all(row["bridge_roles"] == ["input"] for row in comfocool_rows.values()))
    for endpoint in (784, 801, 802, 803):
        check(
            "startup connection state 1" in comfocool_rows[endpoint]["condition_fact"]
            and "does not prove ComfoCool absent" in comfocool_rows[endpoint]["condition_fact"]
        )
    check(
        "startup connection state 2" in comfocool_rows[785]["condition_fact"]
        and "does not prove ComfoCool absent" in comfocool_rows[785]["condition_fact"]
    )

    # Uniform group-independent passive contract: rows and the definition plan
    # expose only the declared endpoint/type/width/role/condition structure.
    receive_rows = [row for row in rows if "receive" in row["bridge_roles"]]
    check(len(receive_rows) == 150)
    row_keys = {
        "key",
        "id",
        "oem_direction",
        "bridge_roles",
        "registration",
        "representation",
        "safety",
        "eligibility",
        "receive_gate",
        "input_gate",
        "conditional",
        "default_enabled",
        "send_authorized",
    }
    check(all(set(row) - {"condition_fact"} == row_keys for row in rows))
    registered_rep_keys = {"selector", "type", "width", "signedness", "endianness"}
    check(
        all(
            set(row["representation"])
            == (registered_rep_keys if row["registration"] == "registered" else registered_rep_keys | {"unresolved"})
            for row in rows
        )
    )
    check(
        tuple(compiler.PdoDefinitionPlan.__dataclass_fields__)
        == (
            "endpoint_id",
            "representation",
            "registered_length",
            "passive_receive_allowed",
            "condition",
            "receive_gate",
        )
    )

    for row in rows:
        entry = {"endpoint": row["id"], "receive": "wildcard", "cache": True, "expose": True}
        if "receive" not in row["bridge_roles"]:
            rejected([entry])
            continue
        plan = compiler.compile_pdo_selections([entry])
        check(plan.rx_capacity == 1 and plan.cache_capacity == 1)
        definition = plan.selections[0].definition
        check(definition.representation == row["representation"]["type"].upper())
        check(definition.registered_length == row["representation"]["width"])
        check((definition.condition != "NONE") == row["conditional"])
        check(definition.receive_gate == row.get("receive_gate"))
        disabled = compiler.compile_pdo_selections([{"endpoint": row["id"], "receive": "none"}])
        check(disabled.rx_capacity == 0 and disabled.cache_capacity == 0)
        receive_only = compiler.compile_pdo_selections([{"endpoint": row["id"], "receive": "wildcard"}])
        check(receive_only.rx_capacity == 1 and receive_only.cache_capacity == 0)
    check(compiler.compile_pdo_selections([]).rx_capacity == 0)
    exact = [{"endpoint": 81, "receive": "exact", "node": n, "cache": True} for n in (0, 1, 63)]
    check(compiler.compile_pdo_selections(exact).cache_capacity == 3)
    for entries in (
        [{"endpoint": 81, "receive": "wildcard", "cache": False, "expose": True}],
        [{"endpoint": 81, "receive": "none", "cache": True}],
        [{"endpoint": 81, "receive": "exact", "node": 64}],
        [{"endpoint": 81, "receive": "wildcard", "node": 1}],
        [{"endpoint": 81, "receive": "wildcard"}, {"endpoint": 81, "receive": "exact", "node": 1}],
        [{"endpoint": 81, "receive": "wildcard"}] * 2,
        [{"endpoint": True, "receive": "wildcard"}],
        [{"endpoint": 81, "receive": "wildcard", "cache": 1}],
        [{"endpoint": 81, "receive": "wildcard", "type": "UINT16"}],
        [{"endpoint": 81, "receive": "wildcard", "control": False}],
        [{"endpoint": 16383, "receive": "wildcard"}],
        [None],
        {},
        None,
    ):
        rejected(entries)
    for mutation in ("width", "type", "selector", "signedness", "endianness"):
        docs = copy.deepcopy(documents)
        row = next(r for r in docs["common"]["pdo_definitions"] if r["id"] == 81)
        row["representation"][mutation] = 999 if mutation in ("width", "selector") else "invalid"
        rejected([{"endpoint": 81, "receive": "wildcard"}], docs)
    # Shared P2 canonical representation rejection: unadopted INT32 (0x07) and
    # adopted non-numeric VERSION (0x0B) are not selected PDO numeric types.
    for selector, type_name, signedness, endianness in (
        (0x07, "int32", "signed", "little"),
        (0x0B, "cn_version", "unsigned", "little"),
    ):
        docs = copy.deepcopy(documents)
        row = next(r for r in docs["common"]["pdo_definitions"] if r["id"] == 81)
        row["representation"].update(
            selector=selector,
            type=type_name,
            width=4,
            signedness=signedness,
            endianness=endianness,
        )
        rejected([{"endpoint": 81, "receive": "wildcard"}], docs)
    rejected([], {"common": {"rmi_units": []}})
    # Actual ESPHome schema must preserve strict axes, not coerce invalid input.
    from esphome import config_validation as cv

    spec = importlib.util.spec_from_file_location("pdo_real_component_schema", COMPONENT / "__init__.py")
    if spec is None or spec.loader is None:
        raise RuntimeError("could not load component __init__.py")
    component = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = component
    spec.loader.exec_module(component)
    for selection in ([], [{"endpoint": 81, "receive": "none"}], exact):
        config = component.CONFIG_SCHEMA({"pdo_selection": selection, "request_ids": []})
        check(config["request_ids"] == [])
    for invalid in (
        [{"endpoint": 81, "receive": "wildcard", "cache": 1}],
        [{"endpoint": 81, "receive": "wildcard", "expose": True}],
    ):
        try:
            component.CONFIG_SCHEMA({"pdo_selection": invalid})
        except cv.Invalid:
            check(True)
        else:
            raise AssertionError("schema coercion bypass")
    source = (COMPONENT / "selection_codegen.py").read_text()
    check("catalogue_codegen" not in source and "rmi_units" not in source)
    check("canonical_representation(" in source and "SELECTORS =" not in source)
    check("declaration_validation.py" in source)
    # All four frozen selection dataclasses must also be slotted.
    slotted = compiler.compile_pdo_selections([{"endpoint": 81, "receive": "wildcard", "cache": True}])
    parsed_entry = compiler._parse_entry({"endpoint": 81, "receive": "wildcard"}, 0)
    check(not hasattr(slotted, "__dict__"))
    check(not hasattr(slotted.selections[0], "__dict__"))
    check(not hasattr(slotted.selections[0].definition, "__dict__"))
    check(not hasattr(parsed_entry, "__dict__"))
    print(f"PASS: {checks} PDO census/selection/schema checks")


if __name__ == "__main__":
    main()
