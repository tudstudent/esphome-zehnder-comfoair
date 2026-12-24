"""Read-only fact lookup and explicit selected resource planning (no ESPHome)."""
import json
from pathlib import Path


def compile_reads(groups, concurrency, timeout_ms=1000):
    if not isinstance(timeout_ms, int) or isinstance(timeout_ms, bool) or timeout_ms != 1000:
        raise ValueError("only timeout_ms=1000 is supported; request and retention must agree")
    if not isinstance(groups, list) or not isinstance(concurrency, int) or isinstance(concurrency, bool):
        raise ValueError("groups must be a list and concurrency an integer")
    catalogue = json.loads(Path(__file__).with_name("read_definitions.json").read_text())
    facts = catalogue["properties"]
    operations = catalogue.get("operations") or {}
    selected, compiled_groups, seen = [], [], set()
    property_cache = property_descriptor = 0
    reply_capacity = sample_capacity = text_capacity = batch_capacity = request_capacity = wire_group_capacity = 0
    value_capacity = descriptor_bytes = 0
    bitmap_cached = 0
    timer_cached = 0
    log_cached = log_bytes = 0
    peers = {1}  # The existing legacy control producer always targets node 1.
    for group in groups:
        if not isinstance(group, dict):
            raise ValueError("invalid read group")
        if type(group.get("enabled", True)) is not bool:
            raise ValueError("enabled must be boolean")
        if not group.get("enabled", True):
            continue
        if group.get("operation") in ("log_count", "log_record"):
            record = group["operation"] == "log_record"
            allowed = {"operation","profile","peer","cache","expose","enabled"} | ({"index","text_capacity"} if record else set())
            if set(group) - allowed: raise ValueError("LOG selection has invalid fields; intent is per call")
            fact = operations.get(group["operation"]) or {}
            if (fact.get("profile") != "common" or fact.get("unit") != 41 or fact.get("subunit") != 1 or
                fact.get("opcode") != (129 if record else 128) or fact.get("selector") != 0 or
                fact.get("request_bytes") != (6 if record else 4) or fact.get("safety") != "mutating" or
                fact.get("project_activation") != "EXPLICIT_MARKER_WRITE_ACK_SERVER_LOOKUP_REQUIRED"):
                raise ValueError("LOG operation contract is missing or malformed")
            peer, index, text = group.get("peer"), group.get("index",0), group.get("text_capacity",0)
            if group.get("profile") != "common" or not isinstance(peer,int) or isinstance(peer,bool) or not 1<=peer<=63:
                raise ValueError("LOG requires explicit common profile and peer 1..63")
            if (not isinstance(index,int) or isinstance(index,bool) or not 0<=index<=65535 or
                not isinstance(text,int) or isinstance(text,bool) or (record and not 1<=text<=249)):
                raise ValueError("LOG record needs uint16 index and local text_capacity 1..249")
            cache, expose = group.get("cache",False),group.get("expose",False)
            if type(cache) is not bool or type(expose) is not bool or expose and not cache:
                raise ValueError("cache/expose must be booleans; expose requires cache")
            identity=(group["operation"],peer,index)
            if identity in seen: raise ValueError("duplicate LOG operation target")
            seen.add(identity);start=len(selected)
            selected.append(dict(kind="log",operation=group["operation"],peer=peer,index=index,text_capacity=text,cache=cache,expose=expose))
            compiled_groups.append(dict(peer=peer,first=start,count=1,multi_get=False))
            reply=7+text if record else 4
            log_cached+=int(cache)
            if cache: log_bytes=max(log_bytes,reply)
            reply_capacity=max(reply_capacity,reply);request_capacity=max(request_capacity,fact["request_bytes"])
            value_capacity=max(value_capacity,4 if record else 1);text_capacity=max(text_capacity,text)
            peers.add(peer);continue
        if group.get("operation") == "timer_evaluation":
            if set(group) - {"operation", "profile", "peer", "subunit", "index", "cache", "expose", "enabled"}:
                raise ValueError("invalid timer_evaluation group; selection is not per-call mutation intent")
            fact = operations.get("timer_evaluation") or {}
            if (fact.get("profile") != "comfoair" or fact.get("unit") != 21 or fact.get("opcode") != 131 or
                    fact.get("wire_index_max_by_subunit") != [11, 1, 1, 1, 1, 1, 1, 1, 2, 1] or
                    fact.get("request_bytes") != 4 or fact.get("reply_bytes") != 14 or
                    fact.get("safety") != "mutating" or fact.get("per_call_intent_required") is not True or
                    fact.get("project_activation") != "EXPLICIT_MUTATION_ACK_SERVER_CHECK_REQUIRED" or
                    fact.get("obligation") != "SERVER_CHECK_REQUIRED" or
                    fact.get("caller") != "client:unit15-gettimerentry"):
                raise ValueError("timer_evaluation operation contract is unavailable or malformed")
            if group.get("profile") != fact["profile"]:
                raise ValueError("timer_evaluation requires explicit comfoair profile")
            peer, subunit, index = (group.get(k) for k in ("peer", "subunit", "index"))
            if (any(not isinstance(v, int) or isinstance(v, bool) for v in (peer, subunit, index)) or not 1 <= peer <= 63 or
                    not 1 <= subunit <= 10 or not 1 <= index <= fact["wire_index_max_by_subunit"][subunit - 1]):
                raise ValueError("timer_evaluation requires ordinary wire peer/subunit/index; no FF or caller+1")
            cache, expose = group.get("cache", False), group.get("expose", False)
            if type(cache) is not bool or type(expose) is not bool or (expose and not cache):
                raise ValueError("cache/expose must be booleans; expose requires cache")
            identity = ("timer_evaluation", peer, subunit, index)
            if identity in seen:
                raise ValueError("duplicate selected timer_evaluation target")
            seen.add(identity)
            start = len(selected)
            selected.append(dict(kind="timer_evaluation", peer=peer, subunit=subunit, index=index,
                                 cache=cache, expose=expose, obligation=fact["obligation"]))
            compiled_groups.append(dict(peer=peer, first=start, count=1, multi_get=False))
            timer_cached += int(cache)
            reply_capacity = max(reply_capacity, fact["reply_bytes"])
            request_capacity = max(request_capacity, fact["request_bytes"])
            value_capacity = max(value_capacity, 5)
            peers.add(peer)
            continue
        if group.get("operation") == "error_bitmap":
            # One canonical Q op80 read per explicitly selected peer. The grant
            # comes from the declared catalogue operation, not from a hardcoded
            # disconnected exception in this compiler.
            if set(group) - {"peer", "profile", "operation", "enabled", "cache", "expose"}:
                raise ValueError("invalid error_bitmap read group")
            if group.get("profile") != "comfoair":
                raise ValueError("error_bitmap requires the explicit comfoair profile")
            peer = group.get("peer")
            if (not isinstance(peer, int) or isinstance(peer, bool)) or not 1 <= peer <= 63:
                raise ValueError("error_bitmap needs an explicit peer 1..63")
            cache, expose = group.get("cache", False), group.get("expose", False)
            if type(cache) is not bool or type(expose) is not bool or (expose and not cache):
                raise ValueError("cache/expose must be booleans; expose requires cache")
            operation = operations.get("error_bitmap")
            if not isinstance(operation, dict):
                raise ValueError("error_bitmap operation contract is unavailable")
            if operation.get("supported") is not True or operation.get("send_authorized") is not True:
                raise ValueError("error_bitmap operation contract is not established")
            if (operation.get("unit") != 3 or operation.get("subunit") != 1 or
                    operation.get("opcode") != 0x80 or operation.get("word_type") != "uint64" or
                    operation.get("words") != 4 or operation.get("reply_bytes") != 32 or
                    operation.get("request_bytes") != 3 or operation.get("clearing") is not False):
                raise ValueError("error_bitmap operation contract is malformed")
            callers = operation.get("callers")
            if not isinstance(callers, list) or len(callers) != 2:
                raise ValueError("error_bitmap operation must link both caller records")
            linked = {row.get("key"): row for row in catalogue["read_constructors"]}
            for key in callers:
                row = linked.get(key)
                if (not isinstance(row, dict) or row.get("send_authorized") is not True or
                        row.get("safety") == "unresolved" or row.get("reply_kind") != "bitmap" or
                        row.get("unit") != operation["unit"] or row.get("opcode") != operation["opcode"]):
                    raise ValueError("error_bitmap caller record does not match the operation")
            identity = ("error_bitmap", peer)
            if identity in seen:
                raise ValueError("duplicate selected error_bitmap peer")
            seen.add(identity)
            start = len(selected)
            selected.append(dict(kind="error_bitmap", peer=peer, profile="comfoair",
                                 operation="error_bitmap", cache=cache, expose=expose))
            compiled_groups.append(dict(peer=peer, first=start, count=1, multi_get=False))
            peers.add(peer)
            bitmap_cached += int(cache)
            reply_capacity = max(reply_capacity, operation["reply_bytes"])
            value_capacity = max(value_capacity, operation["words"])
            request_capacity = max(request_capacity, operation["request_bytes"])
            continue
        if set(group) - {"peer", "properties", "enabled", "operation"}:
            raise ValueError("invalid read group")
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
            obligation = "NONE"
            lookup = read.get("server_lookup")
            if lookup is not None:
                # This is the one declared conditional LOG getter, not a general
                # conditional-presence waiver or a constructor fallback.
                if (lookup != {"condition": "logging-status-enabled", "operation": "get",
                               "read_part": "actual", "obligation": "SERVER_LOOKUP_REQUIRED"} or
                        profile != "common" or (unit, subunit, property_id) != (0x29, 1, 1) or
                        fact["selector"] != 1 or fact["type"] != "uint8" or fact["width"] != 1 or
                        gate.get("kind") != "none" or presence.get("kind") != "conditional" or
                        presence.get("gate") != lookup["condition"]):
                    raise ValueError("server lookup contract does not match the known LOG getter")
                if operation != lookup["operation"] or part != lookup["read_part"]:
                    raise ValueError("server lookup permits only single ACTUAL GET")
                obligation = lookup["obligation"]
            # conditional-actions gates opcodes, not an unconditionally registered
            # unit's property GET. Keep that accepted distinction explicit.
            if obligation == "NONE" and (gate.get("kind") != "none" or presence.get("kind") not in ("unconditional", "conditional-actions")):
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
            selected.append(dict(kind="property", peer=peer, unit=unit, subunit=subunit,
                                 property=property_id, selector=fact["selector"], cache=cache,
                                  expose=expose, text_capacity=local_text, read_part=parts[part],
                                  obligation=obligation))
            grouping.append((unit, subunit))
            reply_bytes += width * (4 if descriptor else 1)
            if cache and descriptor:
                property_descriptor += 1
                descriptor_bytes = max(descriptor_bytes, width * 4)
            elif cache:
                property_cache += 1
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
        cache=property_cache, sample=sample_capacity,
        descriptor=property_descriptor, descriptor_bytes=descriptor_bytes,
        value=value_capacity, batch=batch_capacity, text=text_capacity, request=request_capacity,
        wire_group=wire_group_capacity, bitmap=bitmap_cached, bitmap_bytes=32 if bitmap_cached else 0,
        timer_evaluation=timer_cached, timer_evaluation_bytes=14 if timer_cached else 0,
        log=log_cached, log_bytes=log_bytes))
