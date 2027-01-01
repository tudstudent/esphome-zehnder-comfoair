"""Pure validation of shared Zehnder protocol declarations.

This module validates the P2-owned ``protocol_declarations.json`` document
against the canonical representation selector table and structural declaration
rules. It is standard-library Python only; it does not import ESPHome, select
installation resources, admit operations or grant permissions.
"""

from __future__ import annotations

import json
from collections.abc import Mapping
from dataclasses import dataclass
from pathlib import Path
from types import MappingProxyType


class DeclarationError(ValueError):
    """Raised when a protocol declaration document violates its contract."""


@dataclass(frozen=True, slots=True)
class RepresentationSpec:
    """Canonical declared wire facts for one representation selector."""

    selector: int
    type_name: str
    width: int | None
    signedness: str
    endianness: str
    range_capable: bool
    adopted: bool = True


_CANONICAL_REPRESENTATIONS = {
    0x00: RepresentationSpec(0x00, "bool", 1, "boolean", "not-applicable", False),
    0x01: RepresentationSpec(0x01, "uint8", 1, "unsigned", "not-applicable", True),
    0x02: RepresentationSpec(0x02, "uint16", 2, "unsigned", "little", True),
    0x03: RepresentationSpec(0x03, "uint32", 4, "unsigned", "little", True),
    0x04: RepresentationSpec(0x04, "uint64", 8, "unsigned", "little", True),
    0x05: RepresentationSpec(0x05, "int8", 1, "signed", "not-applicable", True),
    0x06: RepresentationSpec(0x06, "int16", 2, "signed", "little", True),
    0x07: RepresentationSpec(0x07, "int32", 4, "signed", "little", True, adopted=False),
    0x08: RepresentationSpec(0x08, "int64", 8, "signed", "little", True),
    0x09: RepresentationSpec(0x09, "text", None, "text", "not-applicable", False),
    0x0A: RepresentationSpec(0x0A, "cn_time", 4, "unsigned", "little", True, adopted=False),
    0x0B: RepresentationSpec(0x0B, "cn_version", 4, "unsigned", "little", False),
}
CANONICAL_REPRESENTATIONS: Mapping[int, RepresentationSpec] = MappingProxyType(_CANONICAL_REPRESENTATIONS)

_UNIT_KEYS = frozenset({"unit", "max_subunit", "presence", "profile"})
_PROPERTY_KEYS = frozenset(
    {
        "property",
        "subunit_scope",
        "selector",
        "type",
        "width",
        "signedness",
        "endianness",
        "read",
        "gate",
        "eligibility",
        "text",
        "unit",
        "max_subunit",
        "presence",
        "profile",
    }
)
_PROPERTY_OPTIONAL_KEYS = frozenset({"set_facts"})
_READ_KEYS = frozenset({"supported", "type_byte", "range_query", "side_effects"})
_READ_OPTIONAL_KEYS = frozenset({"side_effects_detail"})
_SET_FACTS_REQUIRED_KEYS = frozenset({"gate"})
_SET_FACTS_ALLOWED_KEYS = frozenset({"gate", "rejects_empty_first_byte", "text_max_bytes"})
_PEER_QUERY_KEYS = frozenset(
    {
        "index",
        "unit",
        "property",
        "selector",
        "type",
        "width",
        "endianness",
        "request_type_byte",
        "classification",
        "gate",
        "send_authorized",
        "text",
        "profile",
    }
)
_READ_CONSTRUCTOR_KEYS = frozenset(
    {
        "key",
        "unit",
        "opcode",
        "family",
        "request_fields",
        "reply_kind",
        "classification",
        "safety",
        "gate",
        "send_authorized",
        "local_reply_text_max_bytes",
    }
)


def canonical_representation(selector: int) -> RepresentationSpec:
    """Return the canonical specification for an adopted selector."""
    spec = CANONICAL_REPRESENTATIONS.get(selector)
    if spec is None:
        raise DeclarationError(f"unknown representation selector 0x{selector:02x}")
    if not spec.adopted:
        raise DeclarationError(
            f"representation selector 0x{selector:02x} ({spec.type_name}) is established but not adopted by this P2 foundation"
        )
    return spec


def _mapping(value: object, where: str) -> dict[str, object]:
    if not isinstance(value, dict):
        raise DeclarationError(f"{where}: expected object")
    result: dict[str, object] = {}
    for key, item in value.items():
        if not isinstance(key, str):
            raise DeclarationError(f"{where}: expected string keys")
        result[key] = item
    return result


def _list(value: object, where: str) -> list[object]:
    if not isinstance(value, list):
        raise DeclarationError(f"{where}: expected array")
    return [item for item in value]


def _string(value: object, where: str) -> str:
    if not isinstance(value, str) or value == "":
        raise DeclarationError(f"{where}: expected non-empty string")
    return value


def _loose_string(value: object, where: str) -> str:
    if not isinstance(value, str):
        raise DeclarationError(f"{where}: expected string")
    return value


def _bool(value: object, where: str) -> bool:
    if type(value) is not bool:
        raise DeclarationError(f"{where}: expected boolean")
    return value


def _int(value: object, where: str, minimum: int = 0, maximum: int = 255) -> int:
    if type(value) is not int:
        raise DeclarationError(f"{where}: expected integer")
    if value < minimum or value > maximum:
        raise DeclarationError(f"{where}: integer {value} outside {minimum}..{maximum}")
    return value


def _optional_int(value: object, where: str, minimum: int = 1) -> int | None:
    if value is None:
        return None
    return _int(value, where, minimum, 2**31 - 1)


def _require_keys(mapping: Mapping[str, object], expected: frozenset[str], where: str) -> None:
    actual = frozenset(mapping)
    if actual != expected:
        missing = sorted(expected - actual)
        extra = sorted(actual - expected)
        raise DeclarationError(f"{where}: keys mismatch missing={missing} extra={extra}")


def _require_optional_keys(
    mapping: Mapping[str, object],
    required: frozenset[str],
    optional: frozenset[str],
    where: str,
) -> None:
    actual = frozenset(mapping)
    missing = sorted(required - actual)
    extra = sorted(actual - (required | optional))
    if missing or extra:
        raise DeclarationError(f"{where}: keys mismatch missing={missing} extra={extra}")


def _validate_presence(value: object, where: str) -> None:
    presence = _mapping(value, where)
    if "kind" not in presence:
        raise DeclarationError(f"{where}: missing kind")
    _string(presence["kind"], f"{where}.kind")
    for optional_key in ("gate", "note"):
        if optional_key in presence:
            _loose_string(presence[optional_key], f"{where}.{optional_key}")


def _validate_gate(value: object, where: str) -> None:
    if value is None:
        return
    gate = _mapping(value, where)
    if "kind" not in gate:
        raise DeclarationError(f"{where}: missing kind")
    _string(gate["kind"], f"{where}.kind")
    if "detail" in gate:
        _loose_string(gate["detail"], f"{where}.detail")


def _validate_text_block(
    value: object,
    where: str,
    capacity_key: str,
    *,
    property_get_semantics: bool = False,
) -> None:
    text = _mapping(value, where)
    required = frozenset(
        {
            "capacity_source",
            "local_encoded_capacity_incl_nul",
            "multi_get",
            "nul_in_capacity",
            "nul_terminated",
            capacity_key,
            "read_decode",
        }
    )
    missing = sorted(required - frozenset(text))
    if missing:
        raise DeclarationError(f"{where}: missing keys {missing}")
    capacity_source = _string(text["capacity_source"], f"{where}.capacity_source")
    nul_terminated = _bool(text["nul_terminated"], f"{where}.nul_terminated")
    if not nul_terminated:
        raise DeclarationError(f"{where}.nul_terminated: selector 0x09 TEXT requires NUL termination")
    _string(text["nul_in_capacity"], f"{where}.nul_in_capacity")
    multi_get = _bool(text["multi_get"], f"{where}.multi_get")
    declared_capacity = _optional_int(text[capacity_key], f"{where}.{capacity_key}")
    if capacity_source == "accepted-oem-input":
        if declared_capacity is None:
            raise DeclarationError(f"{where}.{capacity_key}: required for accepted-oem-input")
    elif declared_capacity is not None:
        raise DeclarationError(f"{where}.{capacity_key}: must be null unless capacity_source is accepted-oem-input")
    if property_get_semantics and capacity_source not in {"accepted-oem-input", "caller-local"}:
        raise DeclarationError(
            f"{where}.capacity_source: property GET capacity source must be accepted-oem-input or caller-local"
        )
    local_capacity = _optional_int(
        text["local_encoded_capacity_incl_nul"],
        f"{where}.local_encoded_capacity_incl_nul",
    )
    read_decode = _mapping(text["read_decode"], f"{where}.read_decode")
    if "mode" not in read_decode or "max_bytes" not in read_decode:
        raise DeclarationError(f"{where}.read_decode: requires mode and max_bytes")
    read_mode = _string(read_decode["mode"], f"{where}.read_decode.mode")
    max_bytes = _optional_int(read_decode["max_bytes"], f"{where}.read_decode.max_bytes")
    if property_get_semantics and capacity_source == "caller-local" and (read_mode != "caller-local" or max_bytes is not None):
        raise DeclarationError(
            f"{where}.read_decode: caller-local property requires mode 'caller-local' and null GET max_bytes; "
            "use local_encoded_capacity_incl_nul for a caller-local budget"
        )
    if capacity_source == "accepted-oem-input" and max_bytes != declared_capacity:
        raise DeclarationError(f"{where}.read_decode.max_bytes: must equal {capacity_key} for accepted-oem-input")
    if multi_get and max_bytes is None and local_capacity is None:
        raise DeclarationError(f"{where}: multi_get requires an explicit positive bounded capacity")
    if local_capacity is not None and max_bytes is not None and local_capacity != max_bytes:
        raise DeclarationError(f"{where}: local_encoded_capacity_incl_nul disagrees with read_decode.max_bytes")
    if "write_bound" in text:
        write_bound = text["write_bound"]
        if write_bound is not None:
            bound = _mapping(write_bound, f"{where}.write_bound")
            if "max_bytes" not in bound:
                raise DeclarationError(f"{where}.write_bound: missing max_bytes")
            _optional_int(bound["max_bytes"], f"{where}.write_bound.max_bytes")


def _validate_set_facts(
    value: object,
    prop: Mapping[str, object],
    spec: RepresentationSpec,
    where: str,
) -> None:
    set_facts = _mapping(value, where)
    _require_optional_keys(
        set_facts,
        _SET_FACTS_REQUIRED_KEYS,
        _SET_FACTS_ALLOWED_KEYS - _SET_FACTS_REQUIRED_KEYS,
        where,
    )
    _validate_gate(set_facts["gate"], f"{where}.gate")
    if "rejects_empty_first_byte" in set_facts:
        _bool(set_facts["rejects_empty_first_byte"], f"{where}.rejects_empty_first_byte")
        if spec.type_name != "text":
            raise DeclarationError(f"{where}.rejects_empty_first_byte: requires TEXT property")
    if "text_max_bytes" in set_facts:
        max_bytes = _int(set_facts["text_max_bytes"], f"{where}.text_max_bytes", 1, 2**31 - 1)
        if spec.type_name != "text" or prop["text"] is None:
            raise DeclarationError(f"{where}.text_max_bytes: requires TEXT property")
        text = _mapping(prop["text"], f"{where}.text")
        if "write_bound" not in text or text["write_bound"] is None:
            raise DeclarationError(f"{where}.text_max_bytes: requires text.write_bound")
        bound = _mapping(text["write_bound"], f"{where}.write_bound")
        if "max_bytes" not in bound:
            raise DeclarationError(f"{where}.write_bound: missing max_bytes")
        write_bound_bytes = _optional_int(bound["max_bytes"], f"{where}.write_bound.max_bytes")
        if write_bound_bytes != max_bytes:
            raise DeclarationError(f"{where}.text_max_bytes: disagrees with text.write_bound.max_bytes")


def _validate_representation_fields(
    declaration: Mapping[str, object], where: str, *, check_signedness: bool = True
) -> RepresentationSpec:
    selector = _int(declaration["selector"], f"{where}.selector")
    spec = canonical_representation(selector)
    if _string(declaration["type"], f"{where}.type") != spec.type_name:
        raise DeclarationError(
            f"{where}: declared type {declaration['type']!r} disagrees with selector 0x{selector:02x} ({spec.type_name})"
        )
    width_value = declaration["width"]
    if spec.width is None:
        if width_value is not None:
            raise DeclarationError(f"{where}: selector 0x{selector:02x} must not declare a width")
    elif type(width_value) is not int or width_value != spec.width:
        raise DeclarationError(
            f"{where}: declared width {width_value!r} disagrees with selector 0x{selector:02x} width {spec.width}"
        )
    if check_signedness and _string(declaration["signedness"], f"{where}.signedness") != spec.signedness:
        raise DeclarationError(f"{where}: signedness disagrees with selector 0x{selector:02x}")
    if _string(declaration["endianness"], f"{where}.endianness") != spec.endianness:
        raise DeclarationError(f"{where}: endianness disagrees with selector 0x{selector:02x}")
    return spec


def _validate_units(value: object) -> dict[tuple[str, int], int]:
    units = _list(value, "units")
    by_identity: dict[tuple[str, int], int] = {}
    for index, entry in enumerate(units):
        where = f"units[{index}]"
        unit = _mapping(entry, where)
        _require_keys(unit, _UNIT_KEYS, where)
        profile = _string(unit["profile"], f"{where}.profile")
        unit_id = _int(unit["unit"], f"{where}.unit")
        max_subunit = _int(unit["max_subunit"], f"{where}.max_subunit")
        _validate_presence(unit["presence"], f"{where}.presence")
        identity = (profile, unit_id)
        if identity in by_identity:
            raise DeclarationError(f"{where}: duplicate unit declaration {identity}")
        by_identity[identity] = max_subunit
    return by_identity


def _validate_properties(value: object, units: Mapping[tuple[str, int], int]) -> list[Mapping[str, object]]:
    properties = _list(value, "properties")
    identities: set[tuple[str, int, int, str, int, int]] = set()
    coverage: dict[tuple[str, int, int], list[tuple[int, int]]] = {}
    validated: list[Mapping[str, object]] = []
    for index, entry in enumerate(properties):
        where = f"properties[{index}]"
        prop = _mapping(entry, where)
        _require_optional_keys(prop, _PROPERTY_KEYS, _PROPERTY_OPTIONAL_KEYS, where)
        profile = _string(prop["profile"], f"{where}.profile")
        unit_id = _int(prop["unit"], f"{where}.unit")
        property_id = _int(prop["property"], f"{where}.property")
        max_subunit = _int(prop["max_subunit"], f"{where}.max_subunit")
        unit_identity = (profile, unit_id)
        if unit_identity not in units:
            raise DeclarationError(f"{where}: refers to undeclared unit {unit_identity}")
        if units[unit_identity] != max_subunit:
            raise DeclarationError(
                f"{where}: max_subunit {max_subunit} disagrees with unit {unit_identity} max_subunit {units[unit_identity]}"
            )
        scope = _mapping(prop["subunit_scope"], f"{where}.subunit_scope")
        if "kind" not in scope:
            raise DeclarationError(f"{where}.subunit_scope: missing kind")
        scope_kind = _string(scope["kind"], f"{where}.subunit_scope.kind")
        if scope_kind == "subunit-0":
            if frozenset(scope) != frozenset({"kind"}):
                raise DeclarationError(f"{where}.subunit_scope: subunit-0 carries no range")
            first = last = 0
        elif scope_kind == "range":
            if frozenset(scope) != frozenset({"kind", "first", "last"}):
                raise DeclarationError(f"{where}.subunit_scope: range requires first and last")
            first = _int(scope["first"], f"{where}.subunit_scope.first")
            last = _int(scope["last"], f"{where}.subunit_scope.last")
            if first < 1 or last < first or last > max_subunit:
                raise DeclarationError(f"{where}.subunit_scope: invalid range {first}..{last}")
        else:
            raise DeclarationError(f"{where}.subunit_scope: unknown kind {scope_kind!r}")
        identity = (profile, unit_id, property_id, scope_kind, first, last)
        if identity in identities:
            raise DeclarationError(f"{where}: duplicate property declaration {identity}")
        overlap_key = (profile, unit_id, property_id)
        for existing_first, existing_last in coverage.get(overlap_key, []):
            if first <= existing_last and existing_first <= last:
                raise DeclarationError(
                    f"{where}: overlapping subunit scope for {overlap_key}: "
                    f"{existing_first}..{existing_last} intersects {first}..{last}"
                )
        identities.add(identity)
        coverage.setdefault(overlap_key, []).append((first, last))

        spec = _validate_representation_fields(prop, where)
        _validate_presence(prop["presence"], f"{where}.presence")
        _validate_gate(prop["gate"], f"{where}.gate")
        eligibility = _string(prop["eligibility"], f"{where}.eligibility")
        if eligibility not in {"observe", "control", "review-only", "unresolved"}:
            raise DeclarationError(f"{where}: unknown eligibility {eligibility!r}")

        read = _mapping(prop["read"], f"{where}.read")
        _require_optional_keys(read, _READ_KEYS, _READ_OPTIONAL_KEYS, f"{where}.read")
        _bool(read["supported"], f"{where}.read.supported")
        type_byte = _string(read["type_byte"], f"{where}.read.type_byte")
        if type_byte not in {"actual", "range", "step"}:
            raise DeclarationError(f"{where}.read.type_byte: unknown value {type_byte!r}")
        range_query = _string(read["range_query"], f"{where}.read.range_query")
        if spec.range_capable:
            if range_query != "range+step":
                raise DeclarationError(
                    f"{where}.read.range_query: range-capable selector 0x{spec.selector:02x} requires a range+step declaration"
                )
        elif range_query != "not-rangeable":
            raise DeclarationError(
                f"{where}.read.range_query: non-rangeable selector 0x{spec.selector:02x} must be declared not-rangeable"
            )
        side_effects = _string(read["side_effects"], f"{where}.read.side_effects")
        if "side_effects_detail" in read:
            _string(read["side_effects_detail"], f"{where}.read.side_effects_detail")
        if side_effects == "lazy-state-initialization-possible" and "side_effects_detail" not in read:
            raise DeclarationError(f"{where}.read.side_effects_detail: required for {side_effects}")

        if spec.type_name == "text":
            if prop["text"] is None:
                raise DeclarationError(f"{where}.text: text selector requires text facts")
            _validate_text_block(
                prop["text"],
                f"{where}.text",
                "oem_input_capacity_bytes",
                property_get_semantics=True,
            )
        elif prop["text"] is not None:
            raise DeclarationError(f"{where}.text: non-text selector cannot carry text facts")
        if "set_facts" in prop:
            _validate_set_facts(prop["set_facts"], prop, spec, f"{where}.set_facts")
        validated.append(prop)
    return validated


def _validate_peer_queries(value: object, units: Mapping[tuple[str, int], int]) -> None:
    queries = _list(value, "peer_queries")
    indices: set[int] = set()
    identities: set[tuple[str, int, int, int]] = set()
    for index, entry in enumerate(queries):
        where = f"peer_queries[{index}]"
        query = _mapping(entry, where)
        _require_keys(query, _PEER_QUERY_KEYS, where)
        query_index = _int(query["index"], f"{where}.index", 0, 2**31 - 1)
        if query_index in indices:
            raise DeclarationError(f"{where}: duplicate peer query index {query_index}")
        indices.add(query_index)
        profile = _string(query["profile"], f"{where}.profile")
        unit_id = _int(query["unit"], f"{where}.unit")
        declared_unit_ids = {unit for (_, unit) in units}
        if unit_id not in declared_unit_ids:
            raise DeclarationError(f"{where}: refers to undeclared unit {unit_id}")
        property_id = _int(query["property"], f"{where}.property")
        identity = (profile, unit_id, property_id, query_index)
        if identity in identities:
            raise DeclarationError(f"{where}: duplicate peer query declaration {identity}")
        identities.add(identity)
        spec = _validate_representation_fields(query, where, check_signedness=False)
        request_type = _int(query["request_type_byte"], f"{where}.request_type_byte")
        if request_type == 0 or (request_type & ~0x70) != 0:
            raise DeclarationError(f"{where}.request_type_byte: invalid GET type flags")
        _string(query["classification"], f"{where}.classification")
        _string(query["gate"], f"{where}.gate")
        _bool(query["send_authorized"], f"{where}.send_authorized")
        if spec.type_name == "text":
            if query["text"] is None:
                raise DeclarationError(f"{where}.text: text selector requires text facts")
            _validate_text_block(query["text"], f"{where}.text", "oem_peer_capacity")
        elif query["text"] is not None:
            raise DeclarationError(f"{where}.text: non-text selector cannot carry text facts")


def _validate_request_fields(value: object, where: str) -> None:
    fields = _list(value, where)
    for index, entry in enumerate(fields):
        field_where = f"{where}[{index}]"
        field = _mapping(entry, field_where)
        if "name" not in field or "type" not in field:
            raise DeclarationError(f"{field_where}: requires name and type")
        _string(field["name"], f"{field_where}.name")
        field_type = _string(field["type"], f"{field_where}.type")
        if field_type == "text":
            if "max_length" not in field or "terminator" not in field:
                raise DeclarationError(f"{field_where}: text field requires max_length and terminator")
            _int(field["max_length"], f"{field_where}.max_length", 1, 2**31 - 1)
            _string(field["terminator"], f"{field_where}.terminator")
        else:
            if "width" not in field:
                raise DeclarationError(f"{field_where}: numeric field requires width")
            _int(field["width"], f"{field_where}.width", 1, 8)
        if "domain" in field:
            _mapping(field["domain"], f"{field_where}.domain")


def _validate_read_constructors(value: object) -> None:
    constructors = _list(value, "read_constructors")
    keys: set[str] = set()
    for index, entry in enumerate(constructors):
        where = f"read_constructors[{index}]"
        constructor = _mapping(entry, where)
        _require_keys(constructor, _READ_CONSTRUCTOR_KEYS, where)
        key = _string(constructor["key"], f"{where}.key")
        if key in keys:
            raise DeclarationError(f"{where}: duplicate read constructor key {key!r}")
        keys.add(key)
        _int(constructor["unit"], f"{where}.unit")
        if constructor["opcode"] is not None:
            _int(constructor["opcode"], f"{where}.opcode")
        _string(constructor["family"], f"{where}.family")
        _validate_request_fields(constructor["request_fields"], f"{where}.request_fields")
        _string(constructor["reply_kind"], f"{where}.reply_kind")
        _string(constructor["classification"], f"{where}.classification")
        _string(constructor["safety"], f"{where}.safety")
        _string(constructor["gate"], f"{where}.gate")
        _bool(constructor["send_authorized"], f"{where}.send_authorized")
        _optional_int(
            constructor["local_reply_text_max_bytes"],
            f"{where}.local_reply_text_max_bytes",
        )


def _validate_provenance(value: object) -> None:
    provenance = _mapping(value, "provenance")
    for key in ("authority", "scope", "reconciliation", "unknown_policy", "adopted_issue"):
        if key not in provenance:
            raise DeclarationError(f"provenance: missing {key}")
        _string(provenance[key], f"provenance.{key}")
    if "eligibility_exceptions" not in provenance:
        raise DeclarationError("provenance: missing eligibility_exceptions")
    _list(provenance["eligibility_exceptions"], "provenance.eligibility_exceptions")
    if "retained_records" not in provenance:
        raise DeclarationError("provenance: missing retained_records")
    retained = _mapping(provenance["retained_records"], "provenance.retained_records")
    for key in ("units", "properties", "peer_queries", "read_constructors"):
        if key not in retained:
            raise DeclarationError(f"provenance.retained_records: missing {key}")
        _int(retained[key], f"provenance.retained_records.{key}", 0, 2**31 - 1)


def _validate_eligibility_exceptions(value: object, properties: list[Mapping[str, object]]) -> None:
    exceptions = _list(value, "provenance.eligibility_exceptions")
    seen: set[tuple[str, int, int]] = set()
    for index, entry in enumerate(exceptions):
        where = f"provenance.eligibility_exceptions[{index}]"
        exception = _mapping(entry, where)
        _require_keys(
            exception,
            frozenset(
                {
                    "profile",
                    "unit",
                    "property",
                    "subunit_scope",
                    "selector",
                    "tsv_row",
                    "catalogue_eligibility_row",
                    "retained_eligibility",
                    "retained_from",
                    "provenance",
                }
            ),
            where,
        )
        profile = _string(exception["profile"], f"{where}.profile")
        unit_id = _int(exception["unit"], f"{where}.unit")
        property_id = _int(exception["property"], f"{where}.property")
        selector = _int(exception["selector"], f"{where}.selector")
        _string(exception["tsv_row"], f"{where}.tsv_row")
        if _string(exception["catalogue_eligibility_row"], f"{where}.catalogue_eligibility_row") != "absent":
            raise DeclarationError(f"{where}.catalogue_eligibility_row: must be 'absent'")
        scope = _mapping(exception["subunit_scope"], f"{where}.subunit_scope")
        matches = [
            prop
            for prop in properties
            if prop["profile"] == profile and prop["unit"] == unit_id and prop["property"] == property_id
        ]
        if not matches:
            raise DeclarationError(f"{where}: does not match a declared property")
        matched = [
            prop
            for prop in matches
            if prop["selector"] == selector and _mapping(prop["subunit_scope"], f"{where}.property_subunit_scope") == scope
        ]
        if not matched:
            raise DeclarationError(f"{where}: selector/subunit_scope disagrees with declared property")
        prop = matched[0]
        retained = _string(exception["retained_eligibility"], f"{where}.retained_eligibility")
        if retained not in {"review-only", "unresolved"}:
            raise DeclarationError(f"{where}.retained_eligibility: must remain a non-granting classification")
        if prop["eligibility"] != retained:
            raise DeclarationError(f"{where}.retained_eligibility: disagrees with property eligibility {prop['eligibility']!r}")
        _string(exception["retained_from"], f"{where}.retained_from")
        _string(exception["provenance"], f"{where}.provenance")
        identity = (profile, unit_id, property_id)
        if identity in seen:
            raise DeclarationError(f"{where}: duplicate eligibility exception for {identity}")
        seen.add(identity)


def validate_protocol_declarations(document: object) -> None:
    """Validate one complete protocol declaration document.

    Raises:
        DeclarationError: on any structural, identity or representation mismatch.
    """
    root = _mapping(document, "declaration document")
    if "schema" not in root:
        raise DeclarationError("declaration document: missing schema")
    if _string(root["schema"], "schema") != "zehnder-protocol-declarations/1":
        raise DeclarationError(f"unsupported declaration schema {root['schema']!r}")
    for key in ("provenance", "units", "properties", "peer_queries", "read_constructors"):
        if key not in root:
            raise DeclarationError(f"declaration document: missing {key}")
    _validate_provenance(root["provenance"])
    units = _validate_units(root["units"])
    properties = _validate_properties(root["properties"], units)
    provenance = _mapping(root["provenance"], "provenance")
    _validate_eligibility_exceptions(provenance["eligibility_exceptions"], properties)
    _validate_peer_queries(root["peer_queries"], units)
    _validate_read_constructors(root["read_constructors"])

    retained = _mapping(provenance["retained_records"], "provenance.retained_records")
    actual_counts = {
        "units": len(units),
        "properties": len(properties),
        "peer_queries": len(_list(root["peer_queries"], "peer_queries")),
        "read_constructors": len(_list(root["read_constructors"], "read_constructors")),
    }
    for key, count in actual_counts.items():
        declared = retained[key]
        if type(declared) is not int or declared != count:
            raise DeclarationError(f"provenance.retained_records.{key}: declared {declared!r} but found {count}")


def load_protocol_declarations(path: Path) -> Mapping[str, object]:
    """Read and validate a declaration JSON file from disk."""
    try:
        parsed: object = json.loads(path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as error:
        raise DeclarationError(f"{path}: invalid JSON: {error}") from error
    validate_protocol_declarations(parsed)
    return _mapping(parsed, str(path))
