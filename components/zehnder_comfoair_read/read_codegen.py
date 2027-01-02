"""Read-only shared-declaration lookup and explicit selected read planning.

The shared P2 ``protocol_declarations.json`` is validated through the accepted
``declaration_validation.py`` module; P5 keeps no private fact catalogue. This
compiler owns only P5 installation selection/admission, group/resource planning
and emitted capacities.
"""

from __future__ import annotations

import importlib.util
import sys
from pathlib import Path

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

# P5 admission safety gates owned by this layer. These deny selection of known
# unsafe/unresolved operations until their proper upstream fact/contract work is
# available; they do not replace or edit the shared P2 declaration facts.
_KNOWN_SIDE_EFFECTING_GETS = frozenset({
    # GET lazily fills RF state; no explicit operation-specific intent/admission
    # and truthful uncertainty outcome is implemented in this cut.
    ("comfoair", 0x1B, 0x02),
})
_UNRESOLVED_DECLARATION_OPERATIONS = frozenset({
    # Selected reference facts conflict on this item's selector/representation
    # and requested-vs-reported object; shared research/P2 reconciliation pending.
    ("comfoair", 0x1D, 0x08),
})


def _blocked_operation_reason(profile, unit, property_id):
    key = (profile, unit, property_id)
    if key in _KNOWN_SIDE_EFFECTING_GETS:
        return "known side-effecting GET requires explicit operation-specific intent/admission"
    if key in _UNRESOLVED_DECLARATION_OPERATIONS:
        return "declared selector/representation is unresolved; shared reconciliation pending"
    return None


def load_read_declarations():
    """Load and validate the accepted shared P2 protocol declarations."""
    return load_protocol_declarations(DECLARATIONS_PATH)


def compile_reads(groups, concurrency, timeout_ms=1000):
    if not isinstance(timeout_ms, int) or isinstance(timeout_ms, bool) or timeout_ms != 1000:
        raise ValueError("only timeout_ms=1000 is supported; request and retention must agree")
    if not isinstance(groups, list) or not isinstance(concurrency, int) or isinstance(concurrency, bool):
        raise ValueError("groups must be a list and concurrency an integer")
    catalogue = load_read_declarations()
    facts = catalogue["properties"]
    selected, compiled_groups, seen = [], [], set()
    reply_capacity = sample_capacity = text_capacity = batch_capacity = request_capacity = wire_group_capacity = 0
    value_capacity = descriptor_bytes = 0
    peers = {1}  # The existing legacy control producer always targets node 1.
    for group in groups:
        if not isinstance(group, dict) or set(group) - {"peer", "properties", "enabled", "operation"}:
            raise ValueError("invalid read group")
        if type(group.get("enabled", True)) is not bool:
            raise ValueError("enabled must be boolean")
        if not group.get("enabled", True):
            continue
        peer = group.get("peer")
        props = group.get("properties")
        if (not isinstance(peer, int) or isinstance(peer, bool)) or not 1 <= peer <= 63 or not isinstance(props, list) or not props:
            raise ValueError("an enabled group needs peer 1..63 and properties")
        if len(props) > 32:
            raise ValueError("group exceeds the established bounded batch contract")
        operation = group.get("operation", "get" if len(props) == 1 else "multi_get")
        if operation not in ("get", "multi_get") or (operation == "get" and len(props) != 1):
            raise ValueError("get needs one property; multi_get requires per-member permission")
        start, reply_bytes = len(selected), 0
        grouping = []
        for prop in props:
            if not isinstance(prop, dict) or set(prop) - {"profile", "unit", "subunit", "property", "cache", "expose", "text_capacity", "peer_query", "read_constructor", "read_part"}:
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
            if not isinstance(profile, str) or any((not isinstance(value, int) or isinstance(value, bool)) or not 0 <= value <= 255 for value in (unit, subunit, property_id)):
                raise ValueError("explicit profile/unit/subunit/property required")
            matches = []
            for fact in facts:
                scope = fact["subunit_scope"] or {}
                if fact["profile"] == profile and fact["unit"] == unit and fact["property"] == property_id:
                    if scope.get("kind") == "range" and scope["first"] <= subunit <= scope["last"]:
                        matches.append(fact)
                    elif scope.get("kind") == "subunit-0" and subunit == 0:
                        matches.append(fact)
            if len(matches) != 1:
                raise ValueError("unknown or ambiguous property/subunit")
            fact = matches[0]
            blocked = _blocked_operation_reason(profile, unit, property_id)
            if blocked is not None:
                raise ValueError(blocked)
            # ACTUAL, RANGE and STEP are individually established selected
            # operations. The lower wire type byte is OR-able, but a combined
            # RANGE+STEP request has no distinct accepted selection contract.
            parts = {"actual": 0x10, "range": 0x20, "step": 0x40}
            part = prop.get("read_part", "actual")
            if not isinstance(part, str) or part not in parts:
                raise ValueError("read_part must be actual, range or step")
            descriptor = part != "actual"
            if fact["eligibility"] not in ("observe", "control"):
                raise ValueError("review-only/unresolved read is unavailable")
            text_contract = fact["text"] or {}
            if operation == "multi_get" and text_contract.get("multi_get") is not True:
                raise ValueError("member has no established multi-GET permission")
            read = fact["read"] or {}
            gate = fact["gate"] or {"kind": "none"}
            presence = fact["presence"] or {}
            if read.get("supported") is not True or read.get("side_effects") != "none-proven" or read.get("type_byte") != "actual":
                raise ValueError("GET contract is unsupported or not proven safe")
            if descriptor and (fact["type"] == "text" or read.get("range_query") not in ("range+step", "range+step-asymmetric")):
                raise ValueError("selected RANGE or STEP contract is not established for this property")
            if descriptor and operation != "get":
                raise ValueError("descriptor parts are supported only by single GET")
            # conditional-actions gates opcodes, not an unconditionally registered
            # unit's property GET. Keep that accepted distinction explicit.
            if gate.get("kind") != "none" or presence.get("kind") not in ("unconditional", "conditional-actions"):
                raise ValueError("availability/gate needs an established provider; unknown fails closed")
            identity = (peer, unit, subunit, property_id, parts[part])
            if identity in seen:
                raise ValueError("duplicate selected source")
            seen.add(identity)
            cache, expose = prop.get("cache", False), prop.get("expose", False)
            if type(cache) is not bool or type(expose) is not bool or (expose and not cache):
                raise ValueError("cache/expose must be booleans; expose requires cache")
            if descriptor and expose:
                raise ValueError("descriptor results are not ACTUAL serving samples")
            local_text = prop.get("text_capacity", 0)
            if (not isinstance(local_text, int) or isinstance(local_text, bool)) or not 0 <= local_text <= 64:
                raise ValueError("text_capacity must be an explicit local budget 1..64")
            if fact["type"] == "text":
                if not local_text:
                    raise ValueError("text needs an explicit local NUL-inclusive budget")
                width = local_text
                proven_budget = text_contract.get("read_decode", {}).get("max_bytes")
                if proven_budget is not None and width > proven_budget:
                    raise ValueError("local text budget exceeds the accepted decode bound")
                text_capacity = max(text_capacity, width)
            else:
                if local_text:
                    raise ValueError("numeric values cannot have text capacity")
                width = fact["width"]
                if type(width) is not int or width not in (1, 2, 4, 8):
                    raise ValueError("unknown declared width")
            selected.append(dict(peer=peer, unit=unit, subunit=subunit, property=property_id,
                                 selector=fact["selector"], cache=cache, expose=expose, text_capacity=local_text, read_part=parts[part]))
            grouping.append((unit, subunit))
            reply_bytes += width * (4 if descriptor else 1)
            if cache and descriptor:
                descriptor_bytes = max(descriptor_bytes, width * 4)
            elif cache:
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
        if operation == "multi_get" and wire_groups > 16:
            raise ValueError("multi-GET exceeds the established 16 wire-group bound")
        if request_bytes > 256:
            raise ValueError("request exceeds protocol assembly limit")
        request_capacity = max(request_capacity, request_bytes)
        compiled_groups.append(dict(peer=peer, first=start, count=len(props), multi_get=operation == "multi_get"))
        peers.add(peer)
        reply_capacity = max(reply_capacity, reply_bytes)
        value_capacity = max(value_capacity, 4 if selected[start]["read_part"] != 0x10 else len(props))
        if operation == "multi_get":
            batch_capacity = max(batch_capacity, len(props))
            wire_group_capacity = max(wire_group_capacity, wire_groups)
    if not compiled_groups:
        if concurrency != 0:
            raise ValueError("empty selection requires concurrency: 0")
    elif not 1 <= concurrency <= min(3, len(compiled_groups)):
        raise ValueError("concurrency must name 1..min(3, selected groups) actual producers")
    return dict(selections=selected, groups=compiled_groups, capacities=dict(
        selection=len(selected), group=len(compiled_groups), session=concurrency,
        destination=len(peers) if compiled_groups else 0, reply=reply_capacity,
        cache=sum(item["cache"] and item["read_part"] == 0x10 for item in selected), sample=sample_capacity,
        descriptor=sum(item["cache"] and item["read_part"] != 0x10 for item in selected), descriptor_bytes=descriptor_bytes,
        value=value_capacity, batch=batch_capacity, text=text_capacity, request=request_capacity, wire_group=wire_group_capacity))
