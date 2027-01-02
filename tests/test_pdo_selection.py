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
    check(sum(r["conditional"] for r in rows) == 13)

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
    rows_by_id = {row["id"]: row for row in rows}
    fixed_input_only = set(range(513, 524))
    conditional_input_only = {784, 785, 801, 802, 803} | set(range(1024, 1032))
    input_only_rows = [row for row in rows if row["bridge_roles"] == ["input"]]
    check(len(input_only_rows) == 24)
    check({row["id"] for row in input_only_rows} == fixed_input_only | conditional_input_only)
    check(len(fixed_input_only) == 11 and len(conditional_input_only) == 13)
    check(not (fixed_input_only & conditional_input_only))
    check({row["id"] for row in input_only_rows if row["conditional"]} == conditional_input_only)
    check({row["id"] for row in input_only_rows if not row["conditional"]} == fixed_input_only)
    conditional_ids = {row["id"] for row in rows if row["conditional"]}
    check(len(conditional_ids) == 13 and conditional_ids == conditional_input_only)
    check(conditional_ids <= {row["id"] for row in input_only_rows})
    check(not (conditional_ids & fixed_input_only))
    check(all("condition_fact" in row for row in input_only_rows))
    check(sum("condition_fact" in row for row in rows) == 24)
    check(all(isinstance(row["condition_fact"], str) and row["condition_fact"] for row in input_only_rows))

    # Input-only gate is P7 admission/review-only capability metadata, never
    # P4 receive allocation or a firmware-unreceivability claim.
    input_only_gate = (
        "P7 input admission / review-only capability metadata; not P4 receive allocation and not proof of "
        "firmware unreceivability; explicit validated input operation only if and when P7 authorizes it; "
        "DLC must equal the declared width; never transmitted from feedback or presence"
    )
    check(all(row["input_gate"] == input_only_gate for row in input_only_rows))
    check(all(row["receive_gate"] is None for row in input_only_rows))

    # CO2 per-group RPDOs: device group index is independent of row offset k.
    co2_facts: list[str] = []
    for k in range(8):
        row = rows_by_id[1024 + k]
        check(row["id"] == 1024 + k)
        check(row["bridge_roles"] == ["input"])
        check(row["conditional"] is True)
        fact = row["condition_fact"]
        check(isinstance(fact, str) and bool(fact))
        co2_facts.append(fact)
        check(f"row offset k = {k} (this row ID 0x{0x400 + k:03x})" in fact)
        check("ID range 0x400..0x407" in fact)
        check("device-dependent" in fact)
        check("conditional on device group configuration and per-group peer population" in fact)
        check("device group index is independent of row offset k" in fact)
        check("a qualifying device group can make row k available" in fact)
        check("multiple device groups can make the same row ID available with independent per-group destinations" in fact)
        check("per-group peer-count requirement increases with row offset k" in fact)
        check("declared representation selector 2 / UINT16 / 2-byte length" in fact)
        check("runtime group set, multiplicity, per-group peer counts, peer identity" in fact)
        check("exact meaning of device-side registration/availability conditions remain unresolved" in fact)
        check("conditional one-shot extended RTR request path" in fact)
        check("only for an RPDO-only entry under device-side state conditions whose exact meaning is unresolved" in fact)
        check("one-shot request opportunity is consumed after a successful enqueue" in fact)
        check("no periodic outbound polling, re-arm or cadence is proven" in fact)
        check("RTR receive writes no RPDO data" in fact)
        check("P7 input admission owns execution" in fact)
    check(len(set(co2_facts)) == 8)

    # Fixed RPDO-only rows carry documented device-dependent conditions,
    # one-shot RTR qualification and direct-fixed scope distinct from generic RPDO.
    for endpoint in range(513, 524):
        row = rows_by_id[endpoint]
        width = row["representation"]["width"]
        check(row["conditional"] is False)
        check(row["bridge_roles"] == ["input"])
        check(width in (1, 2))
        fact = row["condition_fact"]
        check(isinstance(fact, str) and bool(fact))
        check("registered fixed RPDO with no TPDO" in fact)
        check("device-side availability and consumer conditions are observed" in fact)
        check("exact runtime conditions and semantic meaning remain unresolved" in fact)
        check("direct fixed registration and consumer paths" in fact)
        check("distinct from the shared generic RPDO registration/consumer family" in fact)
        check("not gated by the shared generic RPDO software-state qualification" in fact)
        check("no claim of universal absence of indirect lifecycle influence beyond the established behavior" in fact)
        check(f"DLC must equal the registered declared width ({width})" in fact)
        check("conditional one-shot extended RTR request path" in fact)
        check("one-shot request opportunity is consumed after a successful enqueue" in fact)
        check("no periodic outbound polling, re-arm or cadence is proven" in fact)
        check("RTR receive writes no RPDO data" in fact)
        check("downstream consumer of the received data is untraced" in fact)
        check("device-side conditions are not P4 passive-admission filters" in fact)
        check("P7 input admission owns execution" in fact)

    # ComfoCool rows: device-dependent startup availability, unknowns not absence.
    comfocool_rows = {row["id"]: row for row in rows if row["id"] in {784, 785, 801, 802, 803}}
    check(set(comfocool_rows) == {784, 785, 801, 802, 803})
    check(all(row["bridge_roles"] == ["input"] for row in comfocool_rows.values()))
    check(all(row["conditional"] is True for row in comfocool_rows.values()))
    availability_phrase = (
        "784/801-803 are available only in one startup connection phase; "
        "785 is available in that phase and in a subsequent startup connection phase"
    )
    for endpoint in (784, 785, 801, 802, 803):
        fact = comfocool_rows[endpoint]["condition_fact"]
        check(isinstance(fact, str) and bool(fact))
        check("device-dependent conditional availability during ComfoCool startup connection" in fact)
        check(availability_phrase in fact)
        check("exact runtime device state, configuration and station conditions are unresolved" in fact)
        check("does not prove ComfoCool absent" in fact)
        check("P7 input admission owns execution" in fact)
    check("physical unit/quantity and meaning unresolved" in comfocool_rows[784]["condition_fact"])
    for endpoint in (801, 802, 803):
        check("physical unit/quantity, remote producer, scale and side unresolved" in comfocool_rows[endpoint]["condition_fact"])
    check("physical unit/quantity unresolved" in comfocool_rows[785]["condition_fact"])

    # No condition_fact anywhere may carry superseded periodic-poll wording or
    # unproven gate/flag semantic labels.
    forbidden_fact_phrases = (
        "periodic outbound RTR poll",
        "periodic-RTR",
        "not already configured",
        "session/group",
        "peer index j =",
    )
    check(all(all(phrase not in row.get("condition_fact", "") for phrase in forbidden_fact_phrases) for row in rows))

    # PDO 212 keeps both/receive+input metadata but its input gate is explicit:
    # registered RPDO protocol entry exists, no established application consumer/target.
    pdo212 = rows_by_id[212]
    check(pdo212["oem_direction"] == "both")
    check(pdo212["bridge_roles"] == ["receive", "input"])
    check(
        pdo212["input_gate"]
        == (
            "registered RPDO CN protocol entry exists, but no application consumer or target is currently "
            "established (not proof of absence); bridge_roles/input_gate are review-only capability metadata "
            "and do NOT authorize input; current bindings keep PDO 212 read-only; explicit validated input "
            "operation only if later authorized; DLC must equal the declared width; never transmitted from "
            "feedback or presence"
        )
    )
    pdo212_gate = pdo212["input_gate"]
    check("registered RPDO CN protocol entry exists" in pdo212_gate)
    check("no application consumer or target is currently established (not proof of absence)" in pdo212_gate)
    check("review-only capability metadata" in pdo212_gate and "do NOT authorize input" in pdo212_gate)
    check("keep PDO 212 read-only" in pdo212_gate)
    check("DLC must equal the declared width" in pdo212_gate)
    check("never transmitted from feedback or presence" in pdo212_gate)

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
        config = component.CONFIG_SCHEMA({"pdo_selection": selection})
        check(config["pdo_selection"] == selection)
    for retired in ("request_ids", "request_interval", "request_delay"):
        try:
            component.CONFIG_SCHEMA({"pdo_selection": [], retired: [] if retired != "request_interval" else "never"})
        except cv.Invalid:
            check(True)
        else:
            raise AssertionError(f"retired polling config accepted: {retired}")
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
    # P4 receive refusal is P4/P7 admission policy, not firmware unreceivability;
    # conditional is receive-availability metadata for 13 conditional input-only rows.
    check("not absence of a firmware RPDO receive path" in source)
    check("P4/P7 input-admission policy" in source)
    check("P7 input-admission scope policy" in source)
    check("13 conditional input-only rows" in source)
    check("bounded established conditions and unknowns" in source)
    check("exact full execution contract" in source)
    boundary_doc = (ROOT / "docs/selected-pdo-raw-boundary.md").read_text()
    boundary_norm = " ".join(boundary_doc.split())
    check("not-already-configured" not in boundary_doc and "corresponding to the row" not in boundary_doc)
    check("device group index is independent of row offset" in boundary_norm)
    check("multiple device groups can make the same row ID available" in boundary_norm)
    check("per-group peer-count requirement increases with row offset" in boundary_norm)
    check("conditional one-shot extended RTR request path" in boundary_norm)
    check("one-shot request opportunity is consumed after a successful enqueue" in boundary_norm)
    check("no periodic outbound" in boundary_norm and "re-arm or cadence" in boundary_norm)
    check("RTR receive writes no RPDO data" in boundary_norm)
    check("does not prove ComfoCool absent" in boundary_norm)
    check("no application consumer or target is currently established (not proof of absence)" in boundary_norm)
    bindings_doc = " ".join((ROOT / "docs/pdo-bindings.md").read_text().split())
    check("PDO 212 has a registered RPDO CN protocol entry" in bindings_doc)
    check("no application consumer or target is currently established (not proof of absence)" in bindings_doc)
    # Direct fixed 513-523 scope vs separately scoped shared generic RPDO qualification.
    fixed_start = boundary_norm.index("Fixed RPDO-only 513")
    generic_start = boundary_norm.index("Shared generic RPDO qualification")
    rtr_start = boundary_norm.index("P7 RTR qualification")
    conditional_start = boundary_norm.index("The `conditional` boolean")
    check(fixed_start < generic_start < rtr_start < conditional_start)
    fixed_section = boundary_norm[fixed_start:generic_start]
    generic_section = boundary_norm[generic_start:rtr_start]
    rtr_section = boundary_norm[rtr_start:conditional_start]
    check("direct fixed registration and consumer paths" in fixed_section)
    check("distinct from the shared generic RPDO registration/consumer family" in fixed_section)
    check("not gated by the shared generic RPDO software-state qualification" in fixed_section)
    check("no claim of universal absence of indirect lifecycle influence" in fixed_section)
    check("shared generic RPDO" in generic_section)
    check("software state" in generic_section and "unresolved" in generic_section)
    check("does not apply to the direct fixed 513" in generic_section)
    check("no specific operational state, service meaning or refresh guard is established" in generic_section)
    check("conditional one-shot extended RTR request path" in rtr_section)
    check("one-shot request opportunity is consumed after a successful enqueue" in rtr_section)
    check("no periodic outbound" in rtr_section and "RTR receive writes no RPDO data" in rtr_section)
    check("session/group" not in boundary_doc)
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
