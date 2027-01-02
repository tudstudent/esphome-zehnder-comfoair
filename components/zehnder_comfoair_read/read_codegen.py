"""Read-only shared-declaration lookup and explicit selected read planning.

The shared P2 ``protocol_declarations.json`` is validated through the accepted
``declaration_validation.py`` module; P5 keeps no private fact catalogue. This
compiler owns only P5 installation selection/admission, group/resource planning
and emitted capacities.
"""

from __future__ import annotations

import importlib.util
import sys
from collections.abc import Mapping
from pathlib import Path
from typing import TypedDict

_READ_COMPONENT = Path(__file__).resolve().parent
_Q_COMPONENT = _READ_COMPONENT.parent / "zehnder_comfoair_q"
_DECLARATION_PATH = _Q_COMPONENT / "declaration_validation.py"
_DECLARATION_SPEC = importlib.util.spec_from_file_location("zehnder_read_declaration_validation", _DECLARATION_PATH)
if _DECLARATION_SPEC is None or _DECLARATION_SPEC.loader is None:
    raise RuntimeError("could not load declaration_validation.py")
_declaration_validation = importlib.util.module_from_spec(_DECLARATION_SPEC)
sys.modules[_DECLARATION_SPEC.name] = _declaration_validation
_DECLARATION_SPEC.loader.exec_module(_declaration_validation)
load_protocol_declarations = _declaration_validation.load_protocol_declarations
DECLARATIONS_PATH = _Q_COMPONENT / "protocol_declarations.json"

_READ_PARTS = {"actual": 0x10, "range": 0x20, "step": 0x40}
_PROPERTY_CONFIG_KEYS = {
    "profile",
    "unit",
    "subunit",
    "property",
    "cache",
    "expose",
    "text_capacity",
    "peer_query",
    "read_constructor",
    "read_part",
}

# Operation-scoped admission owned by P5. Aggregate eligibility and the declared
# text.multi_get capability are formability/catalogue facts, never traffic
# permission. The accepted NODE 01/01/20 GET has a gate:none GET contract with
# caller-local capacity and NUL-only results valid; its aggregate eligibility
# stays review-only, so only this exact operation crosses that classification.
_SCOPED_REVIEW_ONLY_GET = frozenset({("comfoair", 1, 1, 0x14)})
_HMI_MULTI_GET = ("comfoair", 26, 1, 0x04)
_NODE_MULTI_GET = ("comfoair", 1, 1, 0x14)
_SCOPED_MULTI_GET_PAIR = frozenset({_HMI_MULTI_GET, _NODE_MULTI_GET})


class _ReadSelectionPlan(TypedDict):
    """One selected read source in a compiled read plan."""

    peer: int
    unit: int
    subunit: int
    property: int
    selector: int
    cache: bool
    expose: bool
    text_capacity: int
    read_part: int


class _ReadGroupPlan(TypedDict):
    """One compiled group and its selected-slice bounds."""

    peer: int
    first: int
    count: int
    multi_get: bool


class _ReadCapacities(TypedDict):
    """Bounded resource capacities emitted for a read configuration."""

    selection: int
    group: int
    session: int
    destination: int
    reply: int
    cache: int
    sample: int
    descriptor: int
    descriptor_bytes: int
    value: int
    batch: int
    text: int
    request: int
    wire_group: int


class _ReadPlan(TypedDict):
    """Validated selected reads, compiled groups and emitted capacities."""

    selections: list[_ReadSelectionPlan]
    groups: list[_ReadGroupPlan]
    capacities: _ReadCapacities


def load_read_declarations() -> Mapping[str, object]:
    """Load and validate the accepted shared P2 protocol declarations."""
    return load_protocol_declarations(DECLARATIONS_PATH)


def render_runtime_admission_table(declarations: Mapping[str, object] | None = None) -> str:
    """Render the generated C++ runtime admission projection header.

    The table projects the shared P2 declaration facts and P5 single-operation
    admission classification for the public C++ L3b boundary. It is rendered
    from ``declarations`` (default: the shipped shared declarations), carries
    only public protocol facts, and is not an independent protocol catalogue:
    tests require ``read_admission_table.h`` to equal this output byte-for-byte.
    """
    if declarations is None:
        declarations = load_read_declarations()
    properties = declarations.get("properties")
    if not isinstance(properties, list):
        raise TypeError("declarations properties must be a list")
    rows: list[tuple[int, int, int, int, int, int, int, int, int, int, int]] = []
    for fact in properties:
        if not isinstance(fact, Mapping):
            raise TypeError("declaration property must be a mapping")
        scope = fact.get("subunit_scope")
        if not isinstance(scope, Mapping):
            raise TypeError("declaration property scope must be a mapping")
        kind = scope.get("kind")
        if kind == "range":
            first = scope.get("first")
            last = scope.get("last")
        elif kind == "subunit-0":
            first = 0
            last = 0
        else:
            raise ValueError("unknown declaration subunit scope")
        unit = fact.get("unit")
        property_id = fact.get("property")
        selector = fact.get("selector")
        width = fact.get("width")
        profile = fact.get("profile")
        if (
            not isinstance(unit, int)
            or isinstance(unit, bool)
            or not isinstance(property_id, int)
            or isinstance(property_id, bool)
            or not isinstance(first, int)
            or isinstance(first, bool)
            or not isinstance(last, int)
            or isinstance(last, bool)
            or not isinstance(selector, int)
            or isinstance(selector, bool)
            or not isinstance(profile, str)
            or not 0 <= unit <= 255
            or not 0 <= property_id <= 255
            or not 0 <= first <= last <= 255
            or not 0 <= selector <= 0xFF
        ):
            raise ValueError("invalid declaration admission fields")
        if width is None:
            width_value = 0
        elif isinstance(width, int) and not isinstance(width, bool) and 0 <= width <= 8:
            width_value = width
        else:
            raise ValueError("invalid declaration width")
        admitted = [
            1 if _get_admission_error(profile, unit, first, property_id, fact, part) is None else 0
            for part in ("actual", "range", "step")
        ]
        text_contract = fact.get("text")
        if text_contract is None:
            text_bound = 0
            multi_get = 0
        elif isinstance(text_contract, Mapping):
            if fact.get("type") == "text":
                effective = _effective_text_bound(text_contract)
                if effective is None:
                    text_bound = 0
                elif isinstance(effective, int) and not isinstance(effective, bool) and 1 <= effective <= 64:
                    text_bound = effective
                else:
                    raise ValueError("text decode bound must be an integer 1..64")
            else:
                text_bound = 0
            multi_get = 1 if text_contract.get("multi_get") is True else 0
        else:
            raise ValueError("invalid declaration text contract")
        rows.append(
            (
                unit,
                first,
                last,
                property_id,
                selector,
                width_value,
                admitted[0],
                admitted[1],
                admitted[2],
                multi_get,
                text_bound,
            )
        )
    preamble = (
        "#pragma once\n"
        "\n"
        "// Generated runtime admission projection of the accepted shared P2\n"
        "// protocol_declarations.json and P5 operation admission policy. Do not edit\n"
        "// by hand: read_codegen.render_runtime_admission_table() renders this exact\n"
        "// content and tests require byte equality with it. It projects shared facts\n"
        "// for the public C++ L3b admission boundary and is not an independent\n"
        "// catalogue.\n"
        "\n"
        "#include <cstddef>\n"
        "#include <cstdint>\n"
        "\n"
        "namespace zehnder_comfoair_q {\n"
        "\n"
        "struct ReadAdmissionRow {\n"
        "    uint8_t unit;\n"
        "    uint8_t first_subunit;\n"
        "    uint8_t last_subunit;\n"
        "    uint8_t property;\n"
        "    uint8_t selector;\n"
        "    uint8_t width;\n"
        "    uint8_t actual_admitted;\n"
        "    uint8_t range_admitted;\n"
        "    uint8_t step_admitted;\n"
        "    uint8_t multi_get;\n"
        "    uint8_t text_bound;\n"
        "};\n"
        "\n"
        "inline constexpr ReadAdmissionRow READ_ADMISSION_ROWS[] = {\n"
    )
    body = "".join("    {" + ", ".join(str(value) for value in row) + "},\n" for row in rows)
    suffix = (
        "};\n"
        "\n"
        "inline constexpr std::size_t READ_ADMISSION_ROW_COUNT =\n"
        "    sizeof(READ_ADMISSION_ROWS) / sizeof(READ_ADMISSION_ROWS[0]);\n"
        "\n"
        "}  // namespace zehnder_comfoair_q\n"
    )
    return preamble + body + suffix


def _effective_text_bound(text_contract):
    """Return the declared bounded capacity for one TEXT read operation."""
    read_decode = text_contract.get("read_decode") or {}
    proven = read_decode.get("max_bytes")
    if proven is not None:
        return proven
    return text_contract.get("local_encoded_capacity_incl_nul")


def _get_admission_error(profile, unit, subunit, property_id, fact, part):
    """Return a concrete denial reason for one selected GET operation, or None."""
    read = fact["read"] or {}
    gate = fact["gate"] or {"kind": "none"}
    presence = fact["presence"] or {}
    text_contract = fact["text"] or {}
    if read.get("supported") is not True or read.get("type_byte") != "actual":
        return "GET contract is unsupported or not actual"
    side_effects = read.get("side_effects")
    if side_effects != "none-proven":
        return f"GET side effect {side_effects!r} has no operation-specific safe-read admission"
    # conditional-actions gates opcodes, not an unconditionally registered unit's
    # property GET. Keep that accepted distinction explicit.
    if gate.get("kind") != "none" or presence.get("kind") not in ("unconditional", "conditional-actions"):
        return "availability/gate needs an established provider; unknown fails closed"
    key = (profile, unit, subunit, property_id)
    if fact["eligibility"] not in ("observe", "control") and (
        key not in _SCOPED_REVIEW_ONLY_GET
        or fact["type"] != "text"
        or text_contract.get("capacity_source") != "caller-local"
        or (text_contract.get("read_decode") or {}).get("max_bytes") is not None
        or not text_contract.get("local_encoded_capacity_incl_nul")
    ):
        return "review-only/unresolved read is unavailable"
    if part != "actual" and (fact["type"] == "text" or read.get("range_query") != "range+step"):
        return "selected RANGE or STEP contract is not established for this property"
    return None


def _resolve_member(catalogue, prop):
    """Validate one configured property and resolve it against shared facts."""
    if not isinstance(prop, dict) or set(prop) - _PROPERTY_CONFIG_KEYS:
        raise ValueError("invalid read property")
    if "peer_query" in prop:
        matches = [query for query in catalogue["peer_queries"] if query["index"] == prop["peer_query"]]
        if len(matches) != 1:
            raise ValueError("unknown peer-query contract")
        # All shipped peer descriptors are still review-only/unavailable.
        # Do not reinterpret a classification label as read authorization.
        if matches[0]["send_authorized"] is not True:
            raise ValueError("peer-query contract remains review-only/unavailable")
        raise ValueError("peer-query availability/safety provider is not established")
    if "read_constructor" in prop:
        matches = [query for query in catalogue["read_constructors"] if query["key"] == prop["read_constructor"]]
        if len(matches) != 1:
            raise ValueError("unknown read-constructor contract")
        raise ValueError("read-constructor procedure admission is unsupported; no unsafe property fallback")
    profile = prop.get("profile")
    unit, subunit, property_id = (prop.get(key) for key in ("unit", "subunit", "property"))
    if not isinstance(profile, str) or any(
        (not isinstance(value, int) or isinstance(value, bool)) or not 0 <= value <= 255 for value in (unit, subunit, property_id)
    ):
        raise ValueError("explicit profile/unit/subunit/property required")
    matches = []
    for fact in catalogue["properties"]:
        scope = fact["subunit_scope"] or {}
        in_scope = (scope.get("kind") == "range" and scope["first"] <= subunit <= scope["last"]) or (
            scope.get("kind") == "subunit-0" and subunit == 0
        )
        if fact["profile"] == profile and fact["unit"] == unit and fact["property"] == property_id and in_scope:
            matches.append(fact)
    if len(matches) != 1:
        raise ValueError("unknown or ambiguous property/subunit")
    # ACTUAL, RANGE and STEP are individually established selected operations.
    # The lower wire type byte is OR-able, but a combined RANGE+STEP request has
    # no distinct accepted selection contract.
    part = prop.get("read_part", "actual")
    if not isinstance(part, str) or part not in _READ_PARTS:
        raise ValueError("read_part must be actual, range or step")
    cache, expose = prop.get("cache", False), prop.get("expose", False)
    if type(cache) is not bool or type(expose) is not bool or (expose and not cache):
        raise ValueError("cache/expose must be booleans; expose requires cache")
    if part != "actual" and expose:
        raise ValueError("descriptor results are not ACTUAL serving samples")
    local_text = prop.get("text_capacity", 0)
    if (not isinstance(local_text, int) or isinstance(local_text, bool)) or not 0 <= local_text <= 64:
        raise ValueError("text_capacity must be an explicit local budget 1..64")
    return {
        "profile": profile,
        "unit": unit,
        "subunit": subunit,
        "property_id": property_id,
        "fact": matches[0],
        "part": part,
        "cache": cache,
        "expose": expose,
        "local_text": local_text,
    }


def _validate_multi_get_scope(members, identities):
    """Allow only the accepted scoped TEXT pair or the one-member HMI form."""
    for identity in identities:
        if identity not in (_HMI_MULTI_GET, _NODE_MULTI_GET):
            raise ValueError("member has no established scoped multi-GET admission")
    if _NODE_MULTI_GET in identities:
        if len(identities) != 2 or set(identities) != _SCOPED_MULTI_GET_PAIR:
            raise ValueError("NODE multi-GET is limited to the established pair with unit 0x1a/1/4")
    elif identities != [_HMI_MULTI_GET]:
        raise ValueError("multi-GET is limited to the established TEXT pair or one-member HMI form")
    for member in members:
        if member["part"] != "actual":
            raise ValueError("descriptor parts are supported only by single GET")
        text_contract = member["fact"]["text"] or {}
        if member["fact"]["type"] != "text" or text_contract.get("multi_get") is not True:
            raise ValueError("member has no established TEXT multi-GET formability")


def compile_reads(groups: list[dict[str, object]], concurrency: int, timeout_ms: int = 1000) -> _ReadPlan:
    """Compile selected read groups into bounded executable capacities.

    ``groups`` must be a list of group mappings and ``concurrency`` an integer;
    invalid types raise ``TypeError`` and invalid selection/configuration raises
    ``ValueError`` with the established messages. Only ``timeout_ms == 1000`` is
    supported. Returns selected entries, compiled groups and emitted capacities.
    """
    if not isinstance(timeout_ms, int) or isinstance(timeout_ms, bool) or timeout_ms != 1000:
        raise ValueError("only timeout_ms=1000 is supported; request and retention must agree")
    if not isinstance(groups, list) or not isinstance(concurrency, int) or isinstance(concurrency, bool):
        raise TypeError("groups must be a list and concurrency an integer")
    catalogue = load_read_declarations()
    selected: list[_ReadSelectionPlan] = []
    compiled_groups: list[_ReadGroupPlan] = []
    seen: set[tuple[int, int, int, int, int]] = set()
    reply_capacity = sample_capacity = text_capacity = batch_capacity = request_capacity = wire_group_capacity = 0
    value_capacity = descriptor_bytes = 0
    peers = {1}  # The existing control producer always targets node 1.
    for group in groups:
        if not isinstance(group, dict) or set(group) - {"peer", "properties", "enabled", "operation"}:
            raise ValueError("invalid read group")
        if type(group.get("enabled", True)) is not bool:
            raise ValueError("enabled must be boolean")
        if not group.get("enabled", True):
            continue
        peer = group.get("peer")
        props = group.get("properties")
        if (
            (not isinstance(peer, int) or isinstance(peer, bool))
            or not 1 <= peer <= 63
            or not isinstance(props, list)
            or not props
        ):
            raise ValueError("an enabled group needs peer 1..63 and properties")
        if len(props) > 32:
            raise ValueError("group exceeds the established bounded batch contract")
        operation = group.get("operation", "get" if len(props) == 1 else "multi_get")
        if operation not in ("get", "multi_get") or (operation == "get" and len(props) != 1):
            raise ValueError("get needs one property; multi_get requires per-member permission")
        members = [_resolve_member(catalogue, prop) for prop in props]
        identities = [(member["profile"], member["unit"], member["subunit"], member["property_id"]) for member in members]
        if operation == "multi_get":
            _validate_multi_get_scope(members, identities)
        start, reply_bytes = len(selected), 0
        grouping = []
        group_values = len(members) if operation == "multi_get" else 1
        for member in members:
            fact = member["fact"]
            error = _get_admission_error(
                member["profile"],
                member["unit"],
                member["subunit"],
                member["property_id"],
                fact,
                member["part"],
            )
            if error is not None:
                raise ValueError(error)
            text_contract = fact["text"] or {}
            descriptor = member["part"] != "actual"
            if fact["type"] == "text":
                if not member["local_text"]:
                    raise ValueError("text needs an explicit local NUL-inclusive budget")
                bound = _effective_text_bound(text_contract)
                if bound is not None:
                    if not isinstance(bound, int) or isinstance(bound, bool) or bound <= 0:
                        raise ValueError("text contract has no bounded local decode capacity")
                    if member["local_text"] > bound:
                        raise ValueError("local budget exceeds the accepted local decode capacity")
                width = member["local_text"]
                text_capacity = max(text_capacity, width)
            else:
                if member["local_text"]:
                    raise ValueError("numeric values cannot have text capacity")
                width = fact["width"]
                if type(width) is not int or width not in (1, 2, 4, 8):
                    raise ValueError("unknown declared width")
            identity = (peer, member["unit"], member["subunit"], member["property_id"], _READ_PARTS[member["part"]])
            if identity in seen:
                raise ValueError("duplicate selected source")
            seen.add(identity)
            selected.append(
                {
                    "peer": peer,
                    "unit": member["unit"],
                    "subunit": member["subunit"],
                    "property": member["property_id"],
                    "selector": fact["selector"],
                    "cache": member["cache"],
                    "expose": member["expose"],
                    "text_capacity": member["local_text"],
                    "read_part": _READ_PARTS[member["part"]],
                }
            )
            grouping.append((member["unit"], member["subunit"]))
            field_count = 2 if member["part"] == "range" else 1
            if operation == "get":
                group_values = field_count
            reply_bytes += width * field_count
            if member["cache"] and descriptor:
                descriptor_bytes = max(descriptor_bytes, width * field_count)
            elif member["cache"]:
                sample_capacity = max(sample_capacity, width)
        # A group encodes at most 15 properties per consecutive unit/subunit.
        run = 0
        previous = None
        wire_groups = 0
        for item in grouping:
            if item != previous:
                wire_groups += 1
            run = run + 1 if item == previous else 1
            previous = item
            if run > 15:
                raise ValueError("multi-GET unit group exceeds 15 properties")
        if reply_bytes > 256:
            raise ValueError("reply exceeds protocol assembly limit")
        request_bytes = 5 if operation == "get" else 2 + wire_groups * 3 + len(props)
        # Established wire limits remain the shared codec's 15-property group
        # bound, GroupCount byte and 256-byte request/reply assembly limit; there
        # is no fixed 16-group protocol cap.
        if request_bytes > 256:
            raise ValueError("request exceeds protocol assembly limit")
        request_capacity = max(request_capacity, request_bytes)
        compiled_groups.append({"peer": peer, "first": start, "count": len(props), "multi_get": operation == "multi_get"})
        peers.add(peer)
        reply_capacity = max(reply_capacity, reply_bytes)
        value_capacity = max(value_capacity, group_values)
        if operation == "multi_get":
            batch_capacity = max(batch_capacity, len(props))
            wire_group_capacity = max(wire_group_capacity, wire_groups)
    if not compiled_groups:
        if concurrency != 0:
            raise ValueError("empty selection requires concurrency: 0")
    elif not 1 <= concurrency <= min(3, len(compiled_groups)):
        raise ValueError("concurrency must name 1..min(3, selected groups) actual producers")
    return {
        "selections": selected,
        "groups": compiled_groups,
        "capacities": {
            "selection": len(selected),
            "group": len(compiled_groups),
            "session": concurrency,
            "destination": len(peers) if compiled_groups else 0,
            "reply": reply_capacity,
            "cache": sum(item["cache"] and item["read_part"] == 0x10 for item in selected),
            "sample": sample_capacity,
            "descriptor": sum(item["cache"] and item["read_part"] != 0x10 for item in selected),
            "descriptor_bytes": descriptor_bytes,
            "value": value_capacity,
            "batch": batch_capacity,
            "text": text_capacity,
            "request": request_capacity,
            "wire_group": wire_group_capacity,
        },
    }
