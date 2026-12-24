"""Pure validation checks for the shared protocol declarations catalogue."""

from __future__ import annotations

import copy
import importlib.util
import sys
from collections.abc import Callable, Mapping
from pathlib import Path
from typing import NotRequired, Protocol, TypedDict, cast

ROOT = Path(__file__).resolve().parents[1]
VALIDATION_PATH = ROOT / "components/zehnder_comfoair_q/declaration_validation.py"
DECLARATION_PATH = ROOT / "components/zehnder_comfoair_q/protocol_declarations.json"


class Presence(TypedDict):
    """Declared presence marker for a unit or property."""

    kind: str


class SubunitScope(TypedDict):
    """Declared property subunit scope; ranges add first and last."""

    kind: str
    first: NotRequired[int]
    last: NotRequired[int]


class ReadFacts(TypedDict):
    """Declared read capability and side-effect facts for one property."""

    supported: bool
    type_byte: str
    range_query: str
    side_effects: str
    side_effects_detail: NotRequired[str]


class Gate(TypedDict, total=False):
    """Declared condition gate metadata."""

    kind: str
    detail: str


class SetFacts(TypedDict):
    """Declared SET-only operation facts where established."""

    gate: Gate | None
    rejects_empty_first_byte: NotRequired[bool]
    text_max_bytes: NotRequired[int]


class TextReadDecode(TypedDict):
    """Declared text read-decode bounds."""

    mode: str
    max_bytes: int | None


class WriteBound(TypedDict):
    """Declared optional text write bound."""

    max_bytes: int | None


class TextFacts(TypedDict):
    """Declared retained text facts for a property declaration."""

    capacity_source: str
    local_encoded_capacity_incl_nul: int | None
    multi_get: bool
    nul_in_capacity: str
    nul_terminated: bool
    oem_input_capacity_bytes: int | None
    read_decode: TextReadDecode
    write_bound: WriteBound | None


class PeerTextFacts(TypedDict):
    """Declared retained text facts for one peer-query descriptor."""

    capacity_source: str
    local_encoded_capacity_incl_nul: int | None
    multi_get: bool
    nul_in_capacity: str
    nul_terminated: bool
    oem_peer_capacity: int | None
    read_decode: TextReadDecode
    write_bound: WriteBound | None


class UnitRow(TypedDict):
    """Declared unit metadata row."""

    profile: str
    unit: int
    max_subunit: int
    presence: Presence


class PropertyRow(TypedDict):
    """Declared RMI property knowledge row."""

    property: int
    subunit_scope: SubunitScope
    selector: int
    type: str
    width: int | None
    signedness: str
    endianness: str
    read: ReadFacts
    gate: Gate | None
    set_facts: NotRequired[SetFacts]
    eligibility: str
    text: TextFacts | None
    unit: int
    max_subunit: int
    presence: Presence
    profile: str


class PeerQueryRow(TypedDict):
    """Declared retained peer-query descriptor."""

    index: int
    unit: int
    property: int
    selector: int
    type: str
    width: int | None
    endianness: str
    request_type_byte: int
    classification: str
    gate: str
    send_authorized: bool
    text: PeerTextFacts | None
    profile: str


class RequestField(TypedDict, total=False):
    """Declared request-field shape in a read constructor."""

    name: str
    type: str
    width: int
    max_length: int
    terminator: str


class ReadConstructorRow(TypedDict):
    """Declared retained read-constructor descriptor."""

    key: str
    unit: int
    opcode: int | None
    family: str
    request_fields: list[RequestField]
    reply_kind: str
    classification: str
    safety: str
    gate: str
    send_authorized: bool
    local_reply_text_max_bytes: int | None


class RetainedRecords(TypedDict):
    """Knowledge-accounting counts for retained declaration categories."""

    units: int
    properties: int
    peer_queries: int
    read_constructors: int


class EligibilityException(TypedDict):
    """Explicit row-specific eligibility exception record."""

    profile: str
    unit: int
    property: int
    subunit_scope: SubunitScope
    selector: int
    tsv_row: str
    catalogue_eligibility_row: str
    retained_eligibility: str
    retained_from: str
    provenance: str


class Provenance(TypedDict):
    """Declaration provenance and knowledge-accounting metadata."""

    authority: str
    scope: str
    reconciliation: str
    unknown_policy: str
    retained_records: RetainedRecords
    adopted_issue: str
    eligibility_exceptions: list[EligibilityException]


class DeclarationDocument(TypedDict):
    """Complete parsed protocol declaration document."""

    schema: str
    provenance: Provenance
    units: list[UnitRow]
    properties: list[PropertyRow]
    peer_queries: list[PeerQueryRow]
    read_constructors: list[ReadConstructorRow]


class CanonicalRepresentation(Protocol):
    """Canonical representation fields exposed by the validation module."""

    selector: int
    type_name: str
    width: int | None
    signedness: str
    endianness: str
    range_capable: bool
    adopted: bool


class ValidationModule(Protocol):
    """Validation module interface loaded dynamically from the component."""

    DeclarationError: type[ValueError]
    CANONICAL_REPRESENTATIONS: Mapping[int, CanonicalRepresentation]

    def validate_protocol_declarations(self, document: object) -> None:
        """Validate one complete declaration document."""
        ...

    def load_protocol_declarations(self, path: Path) -> DeclarationDocument:
        """Read, validate and return a declaration document."""
        ...

    def canonical_representation(self, selector: int) -> CanonicalRepresentation:
        """Return canonical metadata for one adopted selector."""
        ...


def load_validation_module() -> ValidationModule:
    """Load the stdlib-only validation module from the component directory."""
    spec = importlib.util.spec_from_file_location("declaration_validation", VALIDATION_PATH)
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    # Dynamic import boundary: the loaded module contract is exercised immediately.
    return cast(ValidationModule, module)


def set_field(container: object, key: str, value: object) -> None:
    """Set one field on a copied declaration mapping, including invalid test values."""
    if not isinstance(container, dict):
        raise TypeError("mutation target is not an object")
    container[key] = value


def remove_field(container: object, key: str) -> None:
    """Remove one field from a copied declaration mapping for missing-data tests."""
    if not isinstance(container, dict):
        raise TypeError("mutation target is not an object")
    if key not in container:
        raise AssertionError(f"mutation target has no field {key}")
    del container[key]


def expect_error(validation: ValidationModule, document: object, needle: str, label: str) -> None:
    """Assert that validation raises DeclarationError containing the expected message."""
    try:
        validation.validate_protocol_declarations(document)
    except validation.DeclarationError as error:
        assert needle in str(error), f"{label}: unexpected error {error}"
        return
    raise AssertionError(f"{label}: invalid declaration was accepted")


def expect_accepted(validation: ValidationModule, document: object, label: str) -> None:
    """Assert that a consistent declaration document validates without error."""
    try:
        validation.validate_protocol_declarations(document)
    except validation.DeclarationError as error:
        raise AssertionError(f"{label}: valid declaration was rejected: {error}") from error


def main() -> None:
    """Validate the retained catalogue plus A01/A02/A03 positive and negative cases."""
    validation = load_validation_module()
    document = validation.load_protocol_declarations(DECLARATION_PATH)
    assert document["schema"] == "zehnder-protocol-declarations/1"
    units = document["units"]
    properties = document["properties"]
    peers = document["peer_queries"]
    constructors = document["read_constructors"]
    provenance = document["provenance"]
    assert len(units) == 27 and len(properties) == 169
    assert len(peers) == 96 and len(constructors) == 21

    # Knowledge accounting, not supported-operation counts or permissions.
    assert sum(1 for item in properties if item["selector"] == 0) == 18
    assert sum(1 for item in properties if item["selector"] == 1) == 84
    assert sum(1 for item in properties if item["selector"] == 2) == 34
    assert sum(1 for item in properties if item["selector"] == 6) == 19
    assert sum(1 for item in properties if item["selector"] == 9) == 9
    assert sum(1 for item in properties if item["selector"] == 11) == 5

    node_text = next(item for item in properties if item["unit"] == 1 and item["property"] == 8 and item["profile"] == "comfoair")
    node_text_facts = node_text["text"]
    assert node_text_facts is not None
    assert node_text["type"] == "text" and node_text["width"] is None
    assert node_text_facts["read_decode"]["max_bytes"] == 32
    assert node_text_facts["multi_get"] is True
    node_serial = next(
        item for item in properties if item["unit"] == 1 and item["property"] == 4 and item["profile"] == "comfoair"
    )
    node_serial_facts = node_serial["text"]
    assert node_serial_facts is not None
    assert node_serial_facts["read_decode"]["max_bytes"] is None
    assert node_serial_facts["multi_get"] is False
    assert node_serial_facts["nul_terminated"] is True
    peer_text_row = next(index for index, row in enumerate(document["peer_queries"]) if row["selector"] == 9)
    peer_text_facts = document["peer_queries"][peer_text_row]["text"]
    assert peer_text_facts is not None and peer_text_facts["nul_terminated"] is True
    subunit0_keys = {
        (row["profile"], row["unit"], row["property"]) for row in properties if row["subunit_scope"]["kind"] == "subunit-0"
    }
    assert ("comfoair", 37, 1) in subunit0_keys
    assert any(
        row["profile"] == "comfoair" and row["unit"] == 37 and row["property"] == 1 and row["subunit_scope"]["kind"] == "range"
        for row in properties
    )
    hmi_text = next(item for item in properties if item["unit"] == 26 and item["property"] == 4 and item["profile"] == "comfoair")
    hmi_text_facts = hmi_text["text"]
    assert hmi_text_facts is not None
    assert hmi_text_facts["read_decode"]["max_bytes"] == 32
    assert hmi_text_facts["multi_get"] is True
    node20 = next(item for item in properties if item["profile"] == "comfoair" and item["unit"] == 1 and item["property"] == 20)
    node20_text = node20["text"]
    assert node20_text is not None
    assert node20["eligibility"] == "review-only"
    assert node20["gate"] == {"kind": "none", "detail": "GET has no mode or empty-text gate; NUL-only text results are valid"}
    assert "set_facts" in node20
    assert node20["set_facts"] == {
        "gate": {"kind": "none", "detail": "No mode gate; SET rejects an empty first byte"},
        "rejects_empty_first_byte": True,
        "text_max_bytes": 32,
    }
    assert node20_text["oem_input_capacity_bytes"] is None and node20_text["capacity_source"] == "caller-local"
    assert node20_text["read_decode"] == {"mode": "caller-local", "max_bytes": None}
    assert node20_text["write_bound"] == {"max_bytes": 32}
    assert node20_text["local_encoded_capacity_incl_nul"] == 32
    assert node20_text["multi_get"] is True and node20_text["nul_terminated"] is True
    assert node20_text["nul_in_capacity"] == "unverified"
    for prop_id, capacity in ((8, 32), (11, 32), (12, 32), (13, 3)):
        row = next(
            item for item in properties if item["profile"] == "comfoair" and item["unit"] == 1 and item["property"] == prop_id
        )
        facts = row["text"]
        assert facts is not None
        assert row["eligibility"] == "review-only"
        assert row["gate"] == {
            "kind": "unresolved-or-conditional",
            "detail": "GET gate not demonstrated; SET-only mode condition recorded in set_facts",
        }
        assert "set_facts" in row
        assert row["set_facts"] == {
            "gate": {"kind": "application-mode-4-5", "detail": ": state in {4,5} >8 asserts"},
            "text_max_bytes": capacity,
        }
        assert facts["read_decode"]["max_bytes"] == capacity and facts["write_bound"] == {"max_bytes": capacity}
        assert facts["multi_get"] is True
    rf_row = next(item for item in properties if item["profile"] == "comfoair" and item["unit"] == 27 and item["property"] == 2)
    assert rf_row["selector"] == 0 and rf_row["type"] == "bool"
    assert rf_row["eligibility"] == "observe" and rf_row["gate"] is None
    rf_read = rf_row["read"]
    assert rf_read["side_effects"] == "lazy-state-initialization-possible"
    assert "side_effects_detail" in rf_read
    assert (
        rf_read["side_effects_detail"]
        == "GET lazily initializes RF state when the initialization flag is zero; GET is not side-effect free"
    )
    reset_row = next(item for item in properties if item["read"]["side_effects"] != "none-proven")
    assert reset_row["unit"] == 25 and reset_row["property"] == 2
    assert reset_row["read"]["side_effects"] == "device-reset-possible"
    assert all(query["send_authorized"] is False for query in peers)
    assert all(item["send_authorized"] is False for item in constructors)

    version_spec = validation.canonical_representation(0x0B)
    assert version_spec.type_name == "cn_version"
    assert version_spec.width == 4
    assert version_spec.signedness == "unsigned"
    assert version_spec.endianness == "little"
    assert version_spec.range_capable is True
    assert version_spec.adopted is True
    assert validation.canonical_representation(0x09).type_name == "text"
    time_spec = validation.CANONICAL_REPRESENTATIONS[0x0A]
    assert time_spec.type_name == "cn_time"
    assert time_spec.width == 4
    assert time_spec.signedness == "unsigned"
    assert time_spec.endianness == "little"
    assert time_spec.adopted is False
    int32_spec = validation.CANONICAL_REPRESENTATIONS[0x07]
    assert int32_spec.type_name == "int32"
    assert int32_spec.width == 4
    assert int32_spec.signedness == "signed"
    assert int32_spec.endianness == "little"
    assert int32_spec.adopted is False
    for unsupported, label in ((0x07, "int32"), (0x0A, "cn_time")):
        try:
            validation.canonical_representation(unsupported)
        except validation.DeclarationError as error:
            assert "not adopted" in str(error) and label in str(error)
        else:
            raise AssertionError(f"unadopted selector 0x{unsupported:02x} was accepted")

    version_rows = [item for item in properties if item["selector"] == 0x0B]
    assert [(row["profile"], row["unit"], row["property"]) for row in version_rows] == [
        ("comfoair", 1, 6),
        ("comfoair", 1, 7),
        ("comfoair", 1, 9),
        ("comfoair", 1, 10),
        ("common", 2, 5),
    ]
    assert all(
        row["type"] == "cn_version" and row["width"] == 4 and row["signedness"] == "unsigned" and row["endianness"] == "little"
        for row in version_rows
    )
    version_peers = [query for query in peers if query["selector"] == 0x0B]
    assert len(version_peers) == 1
    version_peer = version_peers[0]
    assert version_peer["index"] == 1
    assert version_peer["type"] == "cn_version" and version_peer["width"] == 4
    assert version_peer["endianness"] == "little"
    assert "signedness" not in version_peer

    assert "eligibility_exceptions" in provenance["reconciliation"]
    assert "operation-specific" in provenance["reconciliation"].lower()
    assert "eligibility exceptions" in provenance["unknown_policy"]
    assert "SET-only" in provenance["unknown_policy"] and "multi_get" in provenance["scope"]
    exceptions = provenance["eligibility_exceptions"]
    assert len(exceptions) == 1
    exception = exceptions[0]
    assert exception == {
        "profile": "comfoair",
        "unit": 32,
        "property": 13,
        "subunit_scope": {"kind": "range", "first": 1, "last": 1},
        "selector": 1,
        "tsv_row": "rmi-prop:20:listB:0d",
        "catalogue_eligibility_row": "absent",
        "retained_eligibility": "review-only",
        "retained_from": "P5 reusable input",
        "provenance": (
            "Current reference TSV row rmi-prop:20:listB:0d supplies selector 0x01 evidence; the current reference "
            "CATALOGUE has no matching rmi-property endpoint eligibility row for unit 32 subunit 1 property 13. The "
            "conservative review-only classification is retained from the P5 reusable input and grants no operation or "
            "permission."
        ),
    }
    unit32_row = next(
        item for item in properties if item["profile"] == "comfoair" and item["unit"] == 32 and item["property"] == 13
    )
    assert unit32_row["subunit_scope"] == {"kind": "range", "first": 1, "last": 1}
    assert unit32_row["selector"] == 1 and unit32_row["type"] == "uint8"
    assert unit32_row["eligibility"] == exception["retained_eligibility"] == "review-only"

    def mutate(mutator: Callable[[DeclarationDocument], None], needle: str, label: str) -> None:
        candidate = copy.deepcopy(document)
        mutator(candidate)
        expect_error(validation, candidate, needle, label)

    mutate(lambda d: d.update(schema="other/1"), "unsupported declaration schema", "schema")
    mutate(lambda d: remove_field(d, "provenance"), "missing provenance", "missing provenance")
    mutate(
        lambda d: d["provenance"]["retained_records"].update(properties=168),
        "declared 168 but found 169",
        "retained count",
    )
    mutate(
        lambda d: d["properties"][0].update(selector=0x0C),
        "unknown representation selector",
        "unknown selector",
    )

    def use_int32(d: DeclarationDocument) -> None:
        row = d["properties"][0]
        row.update(selector=7, type="int32", width=4, signedness="signed", endianness="little")

    mutate(use_int32, "not adopted", "unadopted selector")
    mutate(lambda d: d["properties"][0].update(type="uint16"), "declared type", "type mismatch")
    mutate(lambda d: d["properties"][0].update(width=2), "declared width", "width mismatch")
    signed_row = next(index for index, row in enumerate(document["properties"]) if row["selector"] == 6)
    mutate(
        lambda d: d["properties"][signed_row].update(signedness="unsigned"),
        "signedness disagrees",
        "signedness mismatch",
    )
    little_row = next(index for index, row in enumerate(document["properties"]) if row["selector"] == 2)
    mutate(
        lambda d: d["properties"][little_row].update(endianness="protocol"),
        "endianness disagrees",
        "endianness mismatch",
    )
    version_row = next(index for index, row in enumerate(document["properties"]) if row["selector"] == 0x0B)
    mutate(
        lambda d: d["properties"][version_row].update(endianness="protocol"),
        "endianness disagrees with selector 0x0b",
        "VERSION property endianness",
    )
    mutate(
        lambda d: d["properties"][version_row].update(signedness="not-applicable"),
        "signedness disagrees with selector 0x0b",
        "VERSION property signedness",
    )
    version_peer_index = next(index for index, row in enumerate(document["peer_queries"]) if row["selector"] == 0x0B)
    mutate(
        lambda d: d["peer_queries"][version_peer_index].update(endianness="protocol"),
        "endianness disagrees with selector 0x0b",
        "VERSION peer endianness",
    )
    mutate(
        lambda d: set_field(d["provenance"], "eligibility_exceptions", None),
        "eligibility_exceptions: expected array",
        "eligibility exceptions type",
    )
    mutate(
        lambda d: remove_field(d["provenance"], "eligibility_exceptions"),
        "provenance: missing eligibility_exceptions",
        "missing eligibility exceptions",
    )
    mutate(
        lambda d: d["provenance"]["eligibility_exceptions"][0].update(profile="other"),
        "does not match a declared property",
        "exception unmatched row",
    )
    mutate(
        lambda d: d["provenance"]["eligibility_exceptions"][0].update(unit=254),
        "does not match a declared property",
        "exception wrong unit",
    )
    mutate(
        lambda d: d["provenance"]["eligibility_exceptions"][0].update(selector=2),
        "selector/subunit_scope disagrees with declared property",
        "exception wrong selector",
    )
    mutate(
        lambda d: d["provenance"]["eligibility_exceptions"][0]["subunit_scope"].update(first=2),
        "selector/subunit_scope disagrees with declared property",
        "exception wrong scope",
    )
    mutate(
        lambda d: d["provenance"]["eligibility_exceptions"][0].update(catalogue_eligibility_row="reconciled"),
        "must be 'absent'",
        "exception catalogue claim",
    )
    mutate(
        lambda d: d["provenance"]["eligibility_exceptions"][0].update(retained_eligibility="observe"),
        "must remain a non-granting classification",
        "exception granting eligibility",
    )
    mutate(
        lambda d: d["provenance"]["eligibility_exceptions"][0].update(retained_eligibility="unresolved"),
        "disagrees with property eligibility",
        "exception eligibility mismatch",
    )
    mutate(
        lambda d: unit32_property(d).update(eligibility="observe"),
        "disagrees with property eligibility 'observe'",
        "exception property eligibility drift",
    )
    mutate(
        lambda d: set_field(d["provenance"]["eligibility_exceptions"][0], "tsv_row", ""),
        "tsv_row: expected non-empty string",
        "exception empty tsv row",
    )
    mutate(
        lambda d: remove_field(d["provenance"]["eligibility_exceptions"][0], "retained_from"),
        "keys mismatch",
        "exception missing key",
    )
    mutate(
        lambda d: set_field(d["provenance"]["eligibility_exceptions"][0], "extra", "value"),
        "keys mismatch",
        "exception extra key",
    )
    mutate(
        lambda d: d["provenance"]["eligibility_exceptions"].append(copy.deepcopy(d["provenance"]["eligibility_exceptions"][0])),
        "duplicate eligibility exception",
        "duplicate exception",
    )
    text_row = next(index for index, row in enumerate(document["properties"]) if row["selector"] == 9)
    numeric_row = next(index for index, row in enumerate(document["properties"]) if row["selector"] == 1)
    node20_index = next(
        index
        for index, row in enumerate(document["properties"])
        if row["profile"] == "comfoair" and row["unit"] == 1 and row["property"] == 20
    )
    node08_index = next(
        index
        for index, row in enumerate(document["properties"])
        if row["profile"] == "comfoair" and row["unit"] == 1 and row["property"] == 8
    )
    rf_index = next(
        index
        for index, row in enumerate(document["properties"])
        if row["profile"] == "comfoair" and row["unit"] == 27 and row["property"] == 2
    )
    mutate(lambda d: d["properties"][text_row].update(width=4), "must not declare a width", "text width")
    mutate(
        lambda d: set_field(d["properties"][numeric_row], "text", {}),
        "non-text selector",
        "numeric text",
    )
    mutate(lambda d: d["properties"][text_row].update(text=None), "requires text facts", "text facts")

    def property_text_not_nul_terminated(d: DeclarationDocument) -> None:
        block = d["properties"][text_row]["text"]
        assert block is not None
        block["nul_terminated"] = False

    mutate(
        property_text_not_nul_terminated,
        "selector 0x09 TEXT requires NUL termination",
        "property text termination",
    )

    def peer_text_not_nul_terminated(d: DeclarationDocument) -> None:
        block = d["peer_queries"][peer_text_row]["text"]
        assert block is not None
        block["nul_terminated"] = False

    mutate(
        peer_text_not_nul_terminated,
        "selector 0x09 TEXT requires NUL termination",
        "peer text termination",
    )

    def text_multi_get_without_bound(d: DeclarationDocument) -> None:
        block = d["properties"][text_row]["text"]
        assert block is not None
        block["multi_get"] = True
        block["read_decode"]["max_bytes"] = None
        block["local_encoded_capacity_incl_nul"] = None

    mutate(
        text_multi_get_without_bound,
        "multi_get requires an explicit positive bounded capacity",
        "text multi_get bound",
    )
    mutate(
        lambda d: text_for(d, node20_index).update(local_encoded_capacity_incl_nul=None),
        "multi_get requires an explicit positive bounded capacity",
        "node20 multi_get local-only bound",
    )
    mutate(lambda d: remove_field(set_facts_for(d, node20_index), "gate"), "keys mismatch", "set_facts missing gate")
    mutate(
        lambda d: set_field(set_facts_for(d, node20_index), "extra", "value"),
        "keys mismatch",
        "set_facts extra key",
    )
    mutate(
        lambda d: set_field(set_facts_for(d, node20_index), "rejects_empty_first_byte", "true"),
        "expected boolean",
        "SET rejects empty boolean",
    )
    mutate(
        lambda d: set_facts_for(d, node20_index).update(text_max_bytes=31),
        "disagrees with text.write_bound.max_bytes",
        "SET bound mismatch",
    )
    mutate(
        lambda d: set_field(d["properties"][numeric_row], "set_facts", {"gate": None, "rejects_empty_first_byte": True}),
        "requires TEXT property",
        "SET rejects on numeric",
    )
    mutate(
        lambda d: set_field(d["properties"][numeric_row], "set_facts", {"gate": None, "text_max_bytes": 4}),
        "requires TEXT property",
        "SET bound on numeric",
    )
    mutate(
        lambda d: remove_field(text_for(d, node20_index), "write_bound"),
        "requires text.write_bound",
        "SET bound missing write_bound",
    )
    mutate(
        lambda d: text_for(d, node20_index).update(capacity_source="accepted-oem-input"),
        "required for accepted-oem-input",
        "OEM capacity source missing capacity",
    )
    mutate(
        lambda d: text_for(d, node20_index).update(oem_input_capacity_bytes=32),
        "must be null unless capacity_source is accepted-oem-input",
        "caller-local capacity has OEM input",
    )
    mutate(
        lambda d: set_field(text_for(d, node08_index), "read_decode", {"mode": "oem-capacity", "max_bytes": 31}),
        "must equal oem_input_capacity_bytes for accepted-oem-input",
        "accepted-oem read capacity mismatch",
    )
    mutate(
        lambda d: remove_field(d["properties"][rf_index]["read"], "side_effects_detail"),
        "required for lazy-state-initialization-possible",
        "RF lazy side-effect detail missing",
    )
    mutate(
        lambda d: set_field(d["properties"][rf_index]["read"], "side_effects_detail", ""),
        "side_effects_detail: expected non-empty string",
        "RF lazy side-effect detail empty",
    )
    mutate(
        lambda d: d["properties"][text_row]["read"].update(range_query="range+step"),
        "text selector must be declared not-rangeable",
        "text descriptor",
    )
    mutate(
        lambda d: d["properties"][numeric_row]["read"].update(range_query="not-rangeable"),
        "fixed-width selector requires a range+step declaration",
        "numeric range missing",
    )
    mutate(
        lambda d: d["units"].append(copy.deepcopy(d["units"][0])),
        "duplicate unit declaration",
        "duplicate unit",
    )
    mutate(
        lambda d: d["properties"].append(copy.deepcopy(d["properties"][0])),
        "duplicate property declaration",
        "duplicate property",
    )
    range21_index = next(
        index
        for index, row in enumerate(document["properties"])
        if row["profile"] == "comfoair" and row["unit"] == 21 and row["property"] == 1
    )

    def append_disjoint_scope(d: DeclarationDocument) -> None:
        d["properties"][range21_index]["subunit_scope"] = {"kind": "range", "first": 1, "last": 5}
        second = copy.deepcopy(d["properties"][range21_index])
        second["subunit_scope"] = {"kind": "range", "first": 6, "last": 10}
        d["properties"].append(second)
        d["provenance"]["retained_records"]["properties"] = len(d["properties"])

    disjoint_control = copy.deepcopy(document)
    append_disjoint_scope(disjoint_control)
    expect_accepted(validation, disjoint_control, "disjoint property scope")

    def append_overlapping_scope(d: DeclarationDocument) -> None:
        conflicting = copy.deepcopy(d["properties"][range21_index])
        conflicting["subunit_scope"] = {"kind": "range", "first": 1, "last": 1}
        conflicting.update(selector=2, type="uint16", width=2, signedness="unsigned", endianness="little")
        d["properties"].append(conflicting)
        d["provenance"]["retained_records"]["properties"] = len(d["properties"])

    mutate(
        append_overlapping_scope,
        "overlapping subunit scope for ('comfoair', 21, 1): 1..10 intersects 1..1",
        "overlapping property scope",
    )

    def append_same_layout_overlap(d: DeclarationDocument) -> None:
        overlapping = copy.deepcopy(d["properties"][range21_index])
        overlapping["subunit_scope"] = {"kind": "range", "first": 1, "last": 1}
        d["properties"].append(overlapping)
        d["provenance"]["retained_records"]["properties"] = len(d["properties"])

    mutate(append_same_layout_overlap, "overlapping subunit scope", "same-layout overlapping scope")
    mutate(lambda d: d["properties"][0].update(unit=254), "undeclared unit", "undeclared unit")
    mutate(
        lambda d: d["properties"][0].update(max_subunit=2),
        "disagrees with unit",
        "max_subunit mismatch",
    )
    scope_row = next(index for index, row in enumerate(document["properties"]) if row["subunit_scope"]["kind"] == "range")
    mutate(
        lambda d: remove_field(d["properties"][scope_row]["subunit_scope"], "kind"),
        "subunit_scope: missing kind",
        "missing scope kind",
    )
    mutate(
        lambda d: d["properties"][scope_row]["subunit_scope"].update(first=0),
        "invalid range",
        "invalid subunit range",
    )
    mutate(
        lambda d: d["peer_queries"][1].update(index=d["peer_queries"][0]["index"]),
        "duplicate peer query index",
        "duplicate peer index",
    )
    mutate(
        lambda d: d["peer_queries"][0].update(request_type_byte=0x90),
        "invalid GET type flags",
        "peer request type",
    )
    mutate(
        lambda d: d["read_constructors"][1].update(key=d["read_constructors"][0]["key"]),
        "duplicate read constructor key",
        "duplicate constructor",
    )
    mutate(
        lambda d: d["read_constructors"][0].update(opcode=256),
        "outside 0..255",
        "constructor opcode range",
    )
    mutate(
        lambda d: set_field(d["read_constructors"][0], "send_authorized", "false"),
        "expected boolean",
        "constructor send boolean",
    )

    print(
        "PASS: protocol declaration validation (27 units, 169 properties, "
        "96 peer queries, 21 read constructors; negative cases rejected)"
    )


def set_facts_for(document: DeclarationDocument, index: int) -> SetFacts:
    """Return the required set_facts object for one affected declaration row."""
    row = document["properties"][index]
    assert "set_facts" in row
    return row["set_facts"]


def text_for(document: DeclarationDocument, index: int) -> TextFacts:
    """Return the required text facts object for one TEXT property row."""
    facts = document["properties"][index]["text"]
    assert facts is not None
    return facts


def unit32_property(document: DeclarationDocument) -> PropertyRow:
    """Return the retained unit 32 property 13 declaration row for mutation."""
    return next(
        item for item in document["properties"] if item["profile"] == "comfoair" and item["unit"] == 32 and item["property"] == 13
    )


if __name__ == "__main__":
    main()
