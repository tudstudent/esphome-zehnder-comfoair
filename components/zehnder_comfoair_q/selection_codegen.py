#!/usr/bin/env python3
"""Strict PDO-only selection compiler.

The shipped five-profile PDO census is the sole definition authority. Selection
does not infer polling, cache or exposure. Unknown and input-only receive
definitions fail closed under P4/P7 admission policy: refusing to allocate P4
receive for input-only rows is P7 input-admission scope policy, not absence of a
firmware RPDO receive path. Representation
selector/type/width/signedness/endianness consistency is validated against the
accepted shared P2 declaration authority in ``declaration_validation.py``
instead of a second local representation table; the PDO numeric pipeline accepts
only adopted fixed-width numeric representations. The ``conditional`` boolean is
receive-availability metadata only (currently 13 conditional input-only rows:
ComfoCool 784/785/801-803 and CO2 per-group 1024-1031); each row's
``condition_fact`` projects bounded established conditions and unknowns, not an
exact full execution contract, and P7 owns input admission. The receive contract
is group-independent: the received group byte and full origin are actual sample
provenance, not per-row definition metadata, a selector key or a filter.
"""

from __future__ import annotations

import importlib.util
import sys
from collections.abc import Mapping
from dataclasses import dataclass
from pathlib import Path
from typing import TypeGuard

COMPONENT = Path(__file__).resolve().parent
PDO_ID_MAX = 0x3FFF
NODE_MAX = 0x3F
RECEIVE_VALUES = frozenset({"none", "wildcard", "exact"})
ENTRY_KEYS = frozenset({"endpoint", "receive", "node", "cache", "expose"})
REQUIRED_KEYS = frozenset({"endpoint", "receive"})
# Shared P2 canonical numeric type names supported by the selected PDO pipeline.
# Their uppercase spelling matches the C++ Representation enumerators.
PDO_NUMERIC_TYPES = frozenset({"bool", "uint8", "uint16", "uint32", "uint64", "int8", "int16", "int64"})

_DECLARATION_PATH = COMPONENT / "declaration_validation.py"
_DECLARATION_SPEC = importlib.util.spec_from_file_location("zehnder_pdo_declaration_validation", _DECLARATION_PATH)
if _DECLARATION_SPEC is None or _DECLARATION_SPEC.loader is None:
    raise RuntimeError("could not load declaration_validation.py")
_declaration_validation = importlib.util.module_from_spec(_DECLARATION_SPEC)
sys.modules[_DECLARATION_SPEC.name] = _declaration_validation
_DECLARATION_SPEC.loader.exec_module(_declaration_validation)
canonical_representation = _declaration_validation.canonical_representation
DeclarationError = _declaration_validation.DeclarationError


class PdoSelectionError(ValueError):
    """Explicit, non-silent selection-compiler rejection."""


@dataclass(frozen=True, slots=True)
class PdoDefinitionPlan:
    """Validated declared type and receive contract for one PDO."""

    endpoint_id: int
    representation: str
    registered_length: int
    passive_receive_allowed: bool
    condition: str
    receive_gate: str | None


@dataclass(frozen=True, slots=True)
class PdoSelectionPlan:
    """One explicit selection plan entry with its declared definition."""

    definition: PdoDefinitionPlan
    receive: str
    node: int
    cache: bool
    expose: bool


@dataclass(frozen=True, slots=True)
class PdoSelectionPlanSet:
    """Bounded selected source list and generated RX/cache capacities."""

    selections: tuple[PdoSelectionPlan, ...]
    rx_capacity: int
    cache_capacity: int


def _is_int(value: object) -> TypeGuard[int]:
    """Return true only for a strict integer, excluding booleans."""
    return isinstance(value, int) and not isinstance(value, bool)


def _validate_row_representation(row: Mapping[str, object], endpoint: object) -> tuple[str, int]:
    """Validate one registered row's representation fields against shared P2 facts.

    Returns the canonical ``(type_name, width)`` pair. The PDO pipeline supports
    only adopted fixed-width numeric representations, so TEXT, VERSION and the
    unadopted INT32/TIME selectors reject the complete plan.
    """
    rep = row.get("representation")
    if not isinstance(rep, Mapping):
        raise PdoSelectionError(f"PDO {endpoint}: invalid representation/roles")
    selector = rep.get("selector")
    if not _is_int(selector):
        raise PdoSelectionError(f"PDO {endpoint}: unknown declared type")
    try:
        spec = canonical_representation(selector)
    except DeclarationError as error:
        raise PdoSelectionError(f"PDO {endpoint}: declared representation rejected: {error}") from error
    if spec.type_name not in PDO_NUMERIC_TYPES or spec.width is None:
        raise PdoSelectionError(f"PDO {endpoint}: unsupported PDO representation {spec.type_name}")
    if rep.get("type") != spec.type_name or type(rep.get("width")) is not int or rep["width"] != spec.width:
        raise PdoSelectionError(f"PDO {endpoint}: inconsistent declared type/width")
    if rep.get("signedness") != spec.signedness or rep.get("endianness") != spec.endianness:
        raise PdoSelectionError(f"PDO {endpoint}: inconsistent numeric representation")
    return spec.type_name, spec.width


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
                _validate_row_representation(row, endpoint)
                expected_roles = {"tpdo": ["receive"], "rpdo": ["input"], "both": ["receive", "input"]}
                if row.get("oem_direction") not in expected_roles or roles != expected_roles[row["oem_direction"]]:
                    raise PdoSelectionError(f"PDO {endpoint}: direction/role mismatch")
            elif row.get("registration") == "not-registered":
                if roles or rep.get("selector") is not None or rep.get("type") is not None:
                    raise PdoSelectionError(f"PDO {endpoint}: unregistered definition is not unknown")
            else:
                raise PdoSelectionError(f"PDO {endpoint}: invalid registration")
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
    if row["registration"] != "registered":
        raise PdoSelectionError(f"PDO {endpoint}: unregistered/unknown definition")
    name, width = _validate_row_representation(row, endpoint)
    return PdoDefinitionPlan(
        endpoint,
        name.upper(),
        width,
        "receive" in row["bridge_roles"],
        "COMFOCOOL_PRESENT" if row["conditional"] else "NONE",
        row.get("receive_gate"),
    )


@dataclass(frozen=True, slots=True)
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
            raise PdoSelectionError(f"{where}: entry keys must be strings, got {type(key).__name__}")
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
            if current.receive == "exact" and previous.receive == "exact" and current.node != previous.node:
                continue  # one endpoint on two distinct exact nodes is valid
            if current.receive == previous.receive and current.node == previous.node:
                raise PdoSelectionError(f"duplicate scope: endpoint {current.endpoint} {current.receive} node {current.node}")
            raise PdoSelectionError(f"overlapping scopes: endpoint {current.endpoint} {previous.receive}/{current.receive}")


def compile_pdo_selections(entries: object, documents: object | None = None) -> PdoSelectionPlanSet:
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
                f"endpoint {entry.endpoint} is input-only: P4 receive refusal is P4/P7 input-admission policy, "
                "not absence of a firmware RPDO receive path"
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
