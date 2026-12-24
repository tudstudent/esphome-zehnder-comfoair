"""Build-time SET fact admission and selected resource planning; no runtime IO."""
import json
from pathlib import Path


def _compile_properties(properties):
    if not isinstance(properties, dict):
        raise ValueError("properties must be a mapping; concurrency/outcome_capacity integers")
    facts = json.loads(Path(__file__).with_name("command_definitions.json").read_text())["properties"]
    selected, seen = [], set()
    for key, entry in sorted(properties.items()):
        if not isinstance(key, str) or not key or not isinstance(entry, dict):
            raise ValueError("named property selections required")
        if set(entry) - {"profile", "peer", "unit", "subunit", "property", "enabled"}:
            raise ValueError("unknown command selection field")
        if type(entry.get("enabled", True)) is not bool:
            raise ValueError("enabled must be boolean")
        if not entry.get("enabled", True):
            continue
        profile = entry.get("profile")
        peer, unit, subunit, prop = (entry.get(field) for field in ("peer", "unit", "subunit", "property"))
        if not isinstance(profile, str) or any(not isinstance(value, int) or isinstance(value, bool) for value in (peer, unit, subunit, prop)):
            raise ValueError("explicit profile and integer wire identity required")
        if not 1 <= peer <= 63 or any(not 0 <= value <= 255 for value in (unit, subunit, prop)):
            raise ValueError("wire identity out of bounds")
        matches = []
        for fact in facts:
            scope = fact["subunit_scope"]
            valid_sub = scope.get("kind") == "range" and scope["first"] <= subunit <= scope["last"]
            valid_sub |= scope.get("kind") == "subunit-0" and subunit == 0
            if fact["profile"] == profile and fact["unit"] == unit and fact["property"] == prop and valid_sub:
                matches.append(fact)
        if len(matches) != 1:
            raise ValueError("unknown or ambiguous established SET contract")
        fact = matches[0]
        request_only = (profile, unit, subunit, prop) == ("comfoair", 28, 1, 3) and fact["eligibility"] == "observe"
        if fact["eligibility"] != "control" and not request_only:
            raise ValueError("review-only/unreviewed OBSERVE command is unavailable")
        if fact["safety"] != "mutating" or fact["side_effects"] != "state-change" or not fact["write"]["supported"]:
            raise ValueError("unsupported or unsafe SET contract")
        if (fact["gate"] or {"kind": "none"}).get("kind") != "none" or (fact["presence"] or {}).get("kind") not in ("unconditional", "conditional-actions"):
            raise ValueError("command condition/presence provider is not established")
        if fact["type"] == "text" or fact["width"] not in (1, 2, 4, 8):
            raise ValueError("this numeric SET consumer does not establish a text write path")
        limits = fact["limits"]
        if request_only:
            minimum, maximum = 0, 65535  # Local UINT16/UI budget, not an OEM range.
        elif limits.get("values") == "static" and type(limits.get("min")) is int and type(limits.get("max")) is int:
            minimum, maximum = limits["min"], limits["max"]
        else:
            raise ValueError("SET domain requires an established runtime domain provider")
        if not -(1 << 63) <= minimum <= maximum < (1 << 63):
            raise ValueError("selected numeric domain is not representable by this consumer")
        identity = peer, unit, subunit, prop
        if identity in seen:
            raise ValueError("duplicate selected command target")
        seen.add(identity)
        selected.append(dict(key=key, peer=peer, unit=unit, subunit=subunit, property=prop,
                             selector=fact["selector"], width=fact["width"], minimum=minimum, maximum=maximum,
                             request_only=request_only))
    return selected


def compile_commands(properties, concurrency=None, outcome_capacity=None, timers=None, programs=None, ui_timer_consumers=None, controller_actions=None):
    selected = _compile_properties(properties)
    for row in selected: row["kind"] = "property"
    timers, programs, consumers = timers or {}, programs or {}, ui_timer_consumers or {}
    if not all(isinstance(item, dict) for item in (timers, programs, consumers)):
        raise ValueError("timers/programs/UI consumers must be named mappings")
    facts = json.loads(Path(__file__).with_name("action_definitions.json").read_text())["actions"]
    identities = set()
    for key, entry in sorted(timers.items()):
        if not isinstance(key, str) or not key or not isinstance(entry, dict) or set(entry) - {"profile","peer","unit","subunit","index","enabled"}:
            raise ValueError("explicit named timer identity required")
        if type(entry.get("enabled", True)) is not bool: raise ValueError("enabled must be boolean")
        if not entry.get("enabled", True): continue
        profile, peer, unit, sub, index = entry.get("profile"), entry.get("peer"), entry.get("unit",21), entry.get("subunit"), entry.get("index")
        if any(not isinstance(x,int) or isinstance(x,bool) for x in (peer,unit,sub,index)) or not 1 <= peer <= 63:
            raise ValueError("integer timer wire identity required")
        # Separate project decision for exactly the two reviewed ordinary actions.
        rows = [f for f in facts if f["profile"] == profile and f["unit"] == unit and f["opcode"] in (132,133)]
        if unit != 21 or len(rows) != 2 or {r["opcode"] for r in rows} != {132,133}:
            raise ValueError("no reviewed ordinary timer policy for this identity")
        for row in rows:
            if row["eligibility"] != "review-only" or row["safety"] != "mutating" or row["side_effects"] != "state-change" or row["reply_kind"] != "none":
                raise ValueError("timer fact/policy boundary mismatch")
            if row["gate"]["kind"] != "module-ready" or row["presence"]["kind"] != "unconditional":
                raise ValueError("independent timer condition unavailable; no fabricated provider")
            domain = next(f["domain"] for f in row["request_fields"] if f["name"] == "index")
            bounds = [x for x in domain["by_subunit"] if x["subunit"] == sub]
            if domain["field_base"] != "wire" or domain["caller_to_wire"] != "identity" or len(bounds) != 1 or not bounds[0]["wire_min"] <= index <= bounds[0]["wire_max"]:
                raise ValueError("timer index outside declared per-subunit WIRE domain")
        identity = peer,sub,index
        if identity in identities: raise ValueError("duplicate timer target")
        identities.add(identity)
        selected.append(dict(key=key,kind="timer",peer=peer,unit=21,subunit=sub,property=index,selector=255,width=0,
            minimum=0,maximum=next(x["max"] for x in next(f["domain"] for f in next(r for r in rows if r["opcode"]==132)["request_fields"] if f["name"]=="value")["by_subunit"] if x["subunit"]==sub),request_only=False))
    if controller_actions is None: controller_actions = {}
    if not isinstance(controller_actions, dict): raise ValueError("controller_actions must be a named mapping")
    flag_targets = set()
    for key, entry in sorted(controller_actions.items()):
        if not isinstance(key, str) or not key or not isinstance(entry, dict) or set(entry) - {"profile", "peer", "action", "enabled"}:
            raise ValueError("explicit named controller action selection required")
        if type(entry.get("enabled", True)) is not bool: raise ValueError("enabled must be boolean")
        if not entry.get("enabled", True): continue
        peer, action = entry.get("peer"), entry.get("action")
        if not isinstance(peer, int) or isinstance(peer, bool) or not 1 <= peer <= 63 or not isinstance(action, str):
            raise ValueError("controller action requires peer 1..63 and an established named action")
        rows = [f for f in facts if f.get("command_action") == action and f["profile"] == entry.get("profile")]
        if len(rows) != 1: raise ValueError("controller action contract missing or ambiguous for this explicit profile")
        f = rows[0]
        unit, opcode = f["unit"], f["opcode"]
        if (f["request_fields"] != [] or f["reply_kind"] != "none" or f["reply_fields"] != [] or
            f["subunit_scope"] != {"kind": "range", "first": 1, "last": 1} or
            f["safety"] != "mutating" or f["gate"]["kind"] not in ("none","rf-active","filter-mode1","filter-mode2","telemetry-mode-action-and-transition") or
            f["presence"]["kind"] != "unconditional" or
            f.get("project_activation") != "EXPLICIT_UNKNOWN_EFFECTS_ACK" or f.get("send_authorized") is not True):
            raise ValueError("controller action contract does not establish explicit mutation")
        if (peer, unit, opcode) in flag_targets: raise ValueError("duplicate controller action target")
        flag_targets.add((peer, unit, opcode))
        selected.append(dict(key=key,kind="controller_action",action=action,peer=peer,unit=unit,subunit=1,property=opcode,
            selector=255,width=0,minimum=0,maximum=0,request_only=False))
    if len({x["key"] for x in selected}) != len(selected): raise ValueError("command keys must be unambiguous across target kinds")
    by_key = {x["key"]: (i,x) for i,x in enumerate(selected)}
    program_rows, seen = [], set()
    for key, entry in sorted(programs.items()):
        if not isinstance(key,str) or not isinstance(entry,dict): raise ValueError("named fixed programs required")
        kind = entry.get("kind")
        required = {"auto": ("boost","manual","fan"), "balance": ("supply","extract")}.get(kind)
        if required is None or kind in seen or set(entry) != {"kind",*required} or key in by_key:
            raise ValueError("only one actual Auto/balance definition per kind; no arbitrary workflow")
        expected = {"boost":(1,6),"manual":(8,1),"fan":(1,1),"supply":(6,1),"extract":(7,1)}
        indices=[]; peers=set()
        for field in required:
            item = by_key.get(entry[field])
            if item is None or item[1]["kind"] != "timer" or (item[1]["subunit"],item[1]["property"]) != expected[field]:
                raise ValueError("fixed program requires its actual selected timer contracts")
            indices.append(item[0]); peers.add(item[1]["peer"])
        if len(peers) != 1: raise ValueError("fixed program children must share their actual peer")
        program_rows.append(dict(key=key,kind=kind,first=sum(x["count"] for x in program_rows), count=5 if kind=="auto" else 2,indices=indices))
        seen.add(kind)
    for key, enabled in consumers.items():
        if type(enabled) is not bool or key not in by_key or by_key[key][1]["kind"] != "timer":
            raise ValueError("UI result consumer must name a selected timer")
    for row in selected: row["ui_consumer"] = consumers.get(row["key"],False)
    required_burst = 2 if program_rows else int(bool(selected))
    if concurrency is None: concurrency = required_burst
    children = sum(row["count"] for row in program_rows)
    if outcome_capacity is None: outcome_capacity = max(concurrency, children)
    if any(not isinstance(x,int) or isinstance(x,bool) for x in (concurrency,outcome_capacity)): raise ValueError("integer budgets required")
    if not selected:
        if concurrency or outcome_capacity or programs: raise ValueError("selected-none requires zero budgets")
    elif not required_burst <= concurrency <= min(4,len(selected)) or outcome_capacity < max(concurrency,children):
        raise ValueError("explicit budgets must cover actual concurrency/immediate pair and all configured program child credits; no clamp")
    return dict(selections=selected, programs=program_rows, children=children, concurrency=concurrency,outcomes=outcome_capacity,
        request=max([4+x["width"] for x in selected if x["kind"]=="property"]+[13 if timers and any(x["kind"]=="timer" for x in selected) else 0,
            3 if flag_targets else 0]))
