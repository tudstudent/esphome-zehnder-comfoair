#!/usr/bin/env python3
"""Strict PDO-only selection compiler.

The shipped five-profile PDO census is the sole definition authority. Selection
does not infer polling, cache or exposure. Unknown and input-only receive
definitions fail closed. Conditional rows retain explicit COMFOCOOL_PRESENT
metadata, not a fabricated automatic availability provider.
"""

from __future__ import annotations

from collections.abc import Mapping
from dataclasses import dataclass
from pathlib import Path
from typing import Optional

COMPONENT = Path(__file__).resolve().parent
PDO_ID_MAX = 0x3FFF
NODE_MAX = 0x3F
RECEIVE_VALUES = frozenset({"none", "wildcard", "exact"})
ENTRY_KEYS = frozenset({"endpoint", "receive", "node", "cache", "expose"})
REQUIRED_KEYS = frozenset({"endpoint", "receive"})
REQUEST_OPERATION = "rtr_actual"


class PdoSelectionError(ValueError):
    """Explicit, non-silent selection-compiler rejection."""


@dataclass(frozen=True)
class PdoDefinitionPlan:
    endpoint_id: int
    representation: str
    registered_length: int
    group_set: int
    passive_receive_allowed: bool
    condition: str
    receive_gate: Optional[str]


@dataclass(frozen=True)
class PdoSelectionPlan:
    definition: PdoDefinitionPlan
    receive: str
    node: int
    cache: bool
    expose: bool


@dataclass(frozen=True)
class PdoSelectionPlanSet:
    selections: tuple[PdoSelectionPlan, ...]
    rx_capacity: int
    cache_capacity: int


@dataclass(frozen=True)
class PdoRequestDefinitionPlan:
    endpoint_id: int
    representation: str
    registered_length: int
    group_set: int
    registered: bool
    receive_role: bool
    operation_established: bool
    requires_comfocool: bool


@dataclass(frozen=True)
class PdoRequestPlanSet:
    request_ids: tuple[int, ...]
    definitions: tuple[PdoRequestDefinitionPlan, ...]


SELECTORS = {0: ("bool", 1), 1: ("uint8", 1), 2: ("uint16", 2),
             3: ("uint32", 4), 4: ("uint64", 8), 5: ("int8", 1),
             6: ("int16", 2), 8: ("int64", 8)}

def _is_int(value):
    return isinstance(value, int) and not isinstance(value, bool)

def _resolve_documents(documents):
    import json
    docs = json.loads((COMPONENT / "pdo_definitions.json").read_text()) if documents is None else documents
    if not isinstance(docs, Mapping):
        raise PdoSelectionError("documents must be a profile mapping")
    seen = set()
    for profile, document in docs.items():
        if not isinstance(document, Mapping) or set(document) != {"pdo_definitions"}:
            raise PdoSelectionError(f"{profile}: expected PDO-only document")
        rows = document["pdo_definitions"]
        if not isinstance(rows, list):
            raise PdoSelectionError(f"{profile}: expected PDO list")
        for row in rows:
            if not isinstance(row, Mapping):
                raise PdoSelectionError("expected PDO object")
            endpoint = row.get("id")
            if not _is_int(endpoint) or not 0 <= endpoint <= PDO_ID_MAX or endpoint in seen:
                raise PdoSelectionError("invalid or duplicate PDO id")
            seen.add(endpoint)
            rep = row.get("representation")
            roles = row.get("bridge_roles")
            if not isinstance(rep, Mapping) or not isinstance(roles, list):
                raise PdoSelectionError(f"PDO {endpoint}: invalid representation/roles")
            if any(role not in ("receive", "input") for role in roles) or len(set(roles)) != len(roles):
                raise PdoSelectionError(f"PDO {endpoint}: invalid roles")
            if not isinstance(row.get("conditional"), bool):
                raise PdoSelectionError(f"PDO {endpoint}: conditional must be boolean")
            if row.get("registration") == "registered":
                selector = rep.get("selector")
                if not _is_int(selector) or selector not in SELECTORS:
                    raise PdoSelectionError(f"PDO {endpoint}: unknown declared type")
                name, width = SELECTORS[selector]
                if rep.get("type") != name or type(rep.get("width")) is not int or rep["width"] != width:
                    raise PdoSelectionError(f"PDO {endpoint}: inconsistent declared type/width")
                signedness = "boolean" if name == "bool" else "signed" if name.startswith("int") else "unsigned"
                endian = "not-applicable" if width == 1 else "little"
                if rep.get("signedness") != signedness or rep.get("endianness") != endian:
                    raise PdoSelectionError(f"PDO {endpoint}: inconsistent numeric representation")
                expected_roles = {"tpdo": ["receive"], "rpdo": ["input"], "both": ["receive", "input"]}
                if row.get("oem_direction") not in expected_roles or roles != expected_roles[row["oem_direction"]]:
                    raise PdoSelectionError(f"PDO {endpoint}: direction/role mismatch")
            elif row.get("registration") == "not-registered":
                if roles or rep.get("selector") is not None or rep.get("type") is not None:
                    raise PdoSelectionError(f"PDO {endpoint}: unregistered definition is not unknown")
            else:
                raise PdoSelectionError(f"PDO {endpoint}: invalid registration")
            operation = row.get("request_operation")
            if operation is not None:
                if operation != REQUEST_OPERATION:
                    raise PdoSelectionError(
                        f"PDO {endpoint}: unknown request operation {operation!r}"
                    )
                if row.get("registration") != "registered":
                    raise PdoSelectionError(
                        f"PDO {endpoint}: unregistered row has no request operation"
                    )
                if row.get("oem_direction") not in ("tpdo", "both"):
                    raise PdoSelectionError(
                        f"PDO {endpoint}: request operation requires a TPDO receive role"
                    )
                if "receive" not in roles:
                    raise PdoSelectionError(
                        f"PDO {endpoint}: input-only row has no request operation"
                    )
                if row.get("conditional"):
                    raise PdoSelectionError(
                        f"PDO {endpoint}: conditional row has no established request operation"
                    )
                if row.get("receive_gate") is None:
                    raise PdoSelectionError(
                        f"PDO {endpoint}: request operation requires a receive contract"
                    )
    return docs

def _index_rows(documents):
    rows = {}
    for profile, document in documents.items():
        for row in document.get("pdo_definitions", []):
            endpoint = row.get("id")
            if endpoint in rows:
                raise PdoSelectionError(f"duplicate PDO {endpoint!r} in {profile}")
            rows[endpoint] = row
    return rows


def _definition_from_row(row, endpoint):
    rep = row["representation"]
    if row["registration"] != "registered" or rep.get("selector") not in SELECTORS:
        raise PdoSelectionError(f"PDO {endpoint}: unregistered/unknown definition")
    name, width = SELECTORS[rep["selector"]]
    return PdoDefinitionPlan(endpoint, name.upper(),
        width, 1, "receive" in row["bridge_roles"],
        "COMFOCOOL_PRESENT" if row["conditional"] else "NONE", row.get("receive_gate"))


@dataclass(frozen=True)
class _Entry:
    endpoint: int
    receive: str
    node: int
    cache: bool
    expose: bool


def _parse_entry(raw, index: int) -> _Entry:
    where = f"entry[{index}]"
    if not isinstance(raw, Mapping):
        raise PdoSelectionError(f"{where}: entry must be a mapping")
    for key in raw:
        if not isinstance(key, str):
            raise PdoSelectionError(
                f"{where}: entry keys must be strings, got {type(key).__name__}"
            )
    keys = set(raw)
    unknown = keys - ENTRY_KEYS
    if unknown:
        raise PdoSelectionError(f"{where}: unknown keys {sorted(unknown)}")
    missing = REQUIRED_KEYS - keys
    if missing:
        raise PdoSelectionError(f"{where}: missing required keys {sorted(missing)}")

    endpoint = raw["endpoint"]
    if not _is_int(endpoint) or not 0 <= endpoint <= PDO_ID_MAX:
        raise PdoSelectionError(f"{where}: endpoint must be a strict integer 0..{PDO_ID_MAX}")

    receive = raw["receive"]
    if not isinstance(receive, str) or receive not in RECEIVE_VALUES:
        raise PdoSelectionError(f"{where}: receive must be one of {sorted(RECEIVE_VALUES)}")

    node = raw.get("node", 0)
    if not _is_int(node) or not 0 <= node <= NODE_MAX:
        raise PdoSelectionError(f"{where}: node must be a strict integer 0..{NODE_MAX}")

    cache = raw.get("cache", False)
    if not isinstance(cache, bool):
        raise PdoSelectionError(f"{where}: cache must be a boolean, not {cache!r}")
    expose = raw.get("expose", False)
    if not isinstance(expose, bool):
        raise PdoSelectionError(f"{where}: expose must be a boolean, not {expose!r}")

    if receive in ("wildcard", "none") and node != 0:
        raise PdoSelectionError(f"{where}: {receive} requires node 0")
    if receive == "none":
        if cache or expose:
            raise PdoSelectionError(f"{where}: disabled requires cache=false and expose=false")
    elif expose and not cache:
        raise PdoSelectionError(f"{where}: expose requires cache")

    return _Entry(endpoint=endpoint, receive=receive, node=node, cache=cache, expose=expose)


def _check_scopes(entries) -> None:
    for index in range(len(entries)):
        for other in range(index):
            current = entries[index]
            previous = entries[other]
            if current.endpoint != previous.endpoint:
                continue
            if (
                current.receive == "exact"
                and previous.receive == "exact"
                and current.node != previous.node
            ):
                continue  # one endpoint on two distinct exact nodes is valid
            if current.receive == previous.receive and current.node == previous.node:
                raise PdoSelectionError(
                    f"duplicate scope: endpoint {current.endpoint} {current.receive} node {current.node}"
                )
            raise PdoSelectionError(
                f"overlapping scopes: endpoint {current.endpoint} "
                f"{previous.receive}/{current.receive}"
            )


def _request_definition_from_row(row) -> PdoRequestDefinitionPlan:
    endpoint = row["id"]
    if row["registration"] != "registered":
        return PdoRequestDefinitionPlan(endpoint, "NONE", 0, 1, False, False, False, False)
    representation = row["representation"]
    name, width = SELECTORS[representation["selector"]]
    return PdoRequestDefinitionPlan(
        endpoint_id=endpoint,
        representation=name.upper(),
        registered_length=width,
        group_set=1,
        registered=True,
        receive_role="receive" in row["bridge_roles"],
        operation_established=row.get("request_operation") == REQUEST_OPERATION,
        requires_comfocool=bool(row["conditional"]),
    )


def request_definitions(documents=None) -> tuple[PdoRequestDefinitionPlan, ...]:
    """Project the complete PDO census into checked request definitions.

    The projection is derived from the same validated catalogue used for receive
    selection. Rows without an established operation remain in the table with
    ``operation_established=False``; they are not silently deleted.
    """
    docs = _resolve_documents(documents)
    definitions = [
        _request_definition_from_row(row)
        for document in docs.values()
        for row in document["pdo_definitions"]
    ]
    return tuple(sorted(definitions, key=lambda definition: definition.endpoint_id))


def compile_pdo_requests(entries, documents=None) -> PdoRequestPlanSet:
    """Validate the complete ordered active-request list before any mutation.

    Only established solicitation operations are admitted. A known passive or
    input-only row is not a request grant. The returned definitions contain the
    full catalogue so runtime callers can report the precise fail-closed reason.
    """
    if not isinstance(entries, (list, tuple)):
        raise PdoSelectionError("request_ids must be a list or tuple")
    docs = _resolve_documents(documents)
    rows = _index_rows(docs)
    parsed = []
    for index, raw in enumerate(entries):
        if not _is_int(raw) or not 0 <= raw <= PDO_ID_MAX:
            raise PdoSelectionError(
                f"request_ids[{index}] must be a strict integer 0..{PDO_ID_MAX}"
            )
        parsed.append(raw)
    for endpoint in parsed:
        row = rows.get(endpoint)
        if row is None:
            raise PdoSelectionError(
                f"request endpoint {endpoint} is absent from the catalogue"
            )
        if row["registration"] != "registered":
            raise PdoSelectionError(
                f"request endpoint {endpoint} is unregistered"
            )
        if "receive" not in row["bridge_roles"]:
            raise PdoSelectionError(
                f"request endpoint {endpoint} is input-only"
            )
        if row["conditional"]:
            raise PdoSelectionError(
                f"request endpoint {endpoint} has unknown availability"
            )
        if row.get("request_operation") != REQUEST_OPERATION:
            raise PdoSelectionError(
                f"request endpoint {endpoint} has no established request operation"
            )
    return PdoRequestPlanSet(
        request_ids=tuple(parsed),
        definitions=tuple(sorted(
            (_request_definition_from_row(row)
             for document in docs.values()
             for row in document["pdo_definitions"]),
            key=lambda definition: definition.endpoint_id,
        )),
    )


def compile_pdo_selections(entries, documents=None) -> PdoSelectionPlanSet:
    """Compile explicit selection entries into a deterministic RX/cache plan.

    ``entries`` is a list/tuple of mapping entries. ``documents`` optionally
    supplies a ``{profile: document}`` mapping for tests/tooling; it must pass
    the PDO-only validator. Omitted ``documents`` loads the shipped public
    profiles. ``request_ids`` is never an input and cannot enable cache/expose.
    """
    if not isinstance(entries, (list, tuple)):
        raise PdoSelectionError("entries must be a list or tuple")
    docs = _resolve_documents(documents)
    parsed = [_parse_entry(raw, index) for index, raw in enumerate(entries)]
    _check_scopes(parsed)
    rows = _index_rows(docs)

    selections = []
    for entry in parsed:
        row = rows.get(entry.endpoint)
        if row is None:
            raise PdoSelectionError(f"endpoint {entry.endpoint} is absent from the catalogue")
        definition = _definition_from_row(row, entry.endpoint)
        if entry.receive == "none":
            # Explicit disabled: static identity validated, then omitted from RX.
            continue
        if not definition.passive_receive_allowed:
            raise PdoSelectionError(
                f"endpoint {entry.endpoint} is input-only and cannot be received"
            )
        selections.append(
            PdoSelectionPlan(
                definition=definition,
                receive=entry.receive,
                node=entry.node,
                cache=entry.cache,
                expose=entry.expose,
            )
        )

    return PdoSelectionPlanSet(
        selections=tuple(selections),
        rx_capacity=len(selections),
        cache_capacity=sum(1 for selection in selections if selection.cache),
    )
