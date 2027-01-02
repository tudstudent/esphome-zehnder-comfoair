"""Small read-part/timing configuration checks; no protocol execution."""

from __future__ import annotations

import importlib.util
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
path = ROOT / "components/zehnder_comfoair_read"
spec = importlib.util.spec_from_file_location("read_config", path / "read_codegen.py")
if spec is None or spec.loader is None:
    raise RuntimeError("could not load read_codegen.py")
compiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compiler)


def member(part: str = "actual") -> dict[str, object]:
    """Return a filter test member with the requested read part."""
    return {"profile": "comfoair", "unit": 28, "subunit": 1, "property": 3, "read_part": part, "cache": True}


for part, flag, reply, value, descriptor_bytes in (
    ("actual", 0x10, 2, 1, 0),
    ("range", 0x20, 4, 2, 4),
    ("step", 0x40, 2, 1, 2),
):
    plan = compiler.compile_reads([{"peer": 1, "properties": [member(part)]}], 1)
    assert plan["selections"][0]["read_part"] == flag
    assert plan["capacities"]["reply"] == reply
    assert plan["capacities"]["value"] == value
    assert plan["capacities"]["cache"] == (1 if part == "actual" else 0)
    assert plan["capacities"]["descriptor"] == (0 if part == "actual" else 1)
    assert plan["capacities"]["descriptor_bytes"] == descriptor_bytes

# The accepted facts establish ACTUAL, RANGE and STEP individually. Formable wire
# flags do not grant a combined request for the selected API.
for unsupported in ("range_step", "range+step", "range|step"):
    try:
        compiler.compile_reads([{"peer": 1, "properties": [member(unsupported)]}], 1)
    except ValueError as error:
        assert "read_part must be actual, range or step" in str(error)
    else:
        raise AssertionError("unestablished combined request part accepted: " + unsupported)

separate = compiler.compile_reads([{"peer": 1, "properties": [member("range")]}, {"peer": 1, "properties": [member("step")]}], 1)
assert [item["read_part"] for item in separate["selections"]] == [0x20, 0x40]
assert separate["capacities"]["descriptor"] == 2
assert separate["capacities"]["descriptor_bytes"] == 4
assert separate["capacities"]["value"] == 2

mixed = compiler.compile_reads([{"peer": 1, "properties": [member()]}, {"peer": 1, "properties": [member("range")]}], 1)
assert mixed["capacities"]["cache"] == 1 and mixed["capacities"]["descriptor"] == 1
assert mixed["capacities"]["descriptor_bytes"] == 4 and mixed["capacities"]["value"] == 2
empty = compiler.compile_reads([], 0)
assert all(value == 0 for value in empty["capacities"].values())
# TEXT local budgets are capped by the accepted decode bound when present
# (read_decode.max_bytes, else local_encoded_capacity_incl_nul); rows with both
# absent use the configured 1..64 budget as their bound.
for budget in (1, 16, 32):
    plan = compiler.compile_reads(
        [{"peer": 1, "properties": [{"profile": "comfoair", "unit": 1, "subunit": 1, "property": 20, "text_capacity": budget}]}],
        1,
    )
    assert plan["selections"][0]["text_capacity"] == budget
for budget, fragment in ((0, "budget"), (33, "local budget exceeds"), (64, "local budget exceeds")):
    try:
        compiler.compile_reads(
            [
                {
                    "peer": 1,
                    "properties": [{"profile": "comfoair", "unit": 1, "subunit": 1, "property": 20, "text_capacity": budget}],
                }
            ],
            1,
        )
    except ValueError as error:
        assert fragment in str(error), (budget, str(error))
    else:
        raise AssertionError(f"NODE 01/01/20 out-of-bound text budget accepted: {budget}")
for budget in (1, 16, 32):
    plan = compiler.compile_reads(
        [
            {
                "peer": 1,
                "properties": [{"profile": "comfoair", "unit": 26, "subunit": 1, "property": 4, "text_capacity": budget}],
            }
        ],
        1,
    )
    assert plan["selections"][0]["text_capacity"] == budget
for budget, fragment in ((0, "budget"), (33, "local budget exceeds"), (64, "local budget exceeds")):
    try:
        compiler.compile_reads(
            [
                {
                    "peer": 1,
                    "properties": [{"profile": "comfoair", "unit": 26, "subunit": 1, "property": 4, "text_capacity": budget}],
                }
            ],
            1,
        )
    except ValueError as error:
        assert fragment in str(error), (budget, str(error))
    else:
        raise AssertionError(f"HMI 0x1a/1/4 out-of-bound text budget accepted: {budget}")
for unit, prop in ((1, 4), (0x16, 3), (0x20, 3)):
    for budget in (1, 64):
        plan = compiler.compile_reads(
            [
                {
                    "peer": 1,
                    "properties": [
                        {"profile": "comfoair", "unit": unit, "subunit": 1, "property": prop, "text_capacity": budget}
                    ],
                }
            ],
            1,
        )
        assert plan["selections"][0]["text_capacity"] == budget
    try:
        compiler.compile_reads(
            [
                {
                    "peer": 1,
                    "properties": [{"profile": "comfoair", "unit": unit, "subunit": 1, "property": prop, "text_capacity": 65}],
                }
            ],
            1,
        )
    except ValueError as error:
        assert "text_capacity" in str(error)
    else:
        raise AssertionError(f"out-of-range local text budget accepted: {unit:#x}/{prop:#x}")
for duration in (0, 999, 1001, 2000, 0x80000000, True):
    try:
        compiler.compile_reads([], 0, duration)
    except ValueError as error:
        assert "request and retention" in str(error)
    else:
        raise AssertionError("unsupported duration accepted")
text = {"profile": "comfoair", "unit": 26, "subunit": 1, "property": 4, "read_part": "range", "text_capacity": 16}
try:
    compiler.compile_reads([{"peer": 1, "properties": [text]}], 1)
except ValueError as error:
    assert "RANGE or STEP" in str(error)
else:
    raise AssertionError("text descriptor accepted")
for forbidden in ("decode_representation(", "decode_rmi_get_reply(", "decode_rmi_multi_get_reply("):
    assert forbidden not in (path / "reported_store.h").read_text()
    assert forbidden not in (path / "reported_serving.h").read_text()
store_source = (path / "reported_store.h").read_text()
assert "RawStateStore<" in store_source and "advance_commit_identity" not in store_source
assert "get_raw_state" in store_source and "store_.commit(" in store_source
assert "Store trial = store_;" in store_source and "store_ = trial;" in store_source
codegen = (path / "read_codegen.py").read_text()
assert "range_step" not in codegen
assert "range+step-asymmetric" not in codegen
assert "16 wire-group" not in codegen and "established 16" not in codegen
assert (path / "read_admission_table.h").read_text(encoding="utf-8") == compiler.render_runtime_admission_table()
# The shared codec keeps established multi-GET wire bounds (no fixed 16-group cap);
# scoped admission still emits one or two wire groups for the admitted forms.
pair_members = [
    {"profile": "comfoair", "unit": 1, "subunit": 1, "property": 20, "text_capacity": 16},
    {"profile": "comfoair", "unit": 26, "subunit": 1, "property": 4, "text_capacity": 16},
]
for ordered in (pair_members, list(reversed(pair_members))):
    plan = compiler.compile_reads([{"peer": 1, "properties": ordered}], 1)
    assert plan["capacities"]["wire_group"] == 2 and plan["capacities"]["request"] == 10
    assert plan["capacities"]["batch"] == 2 and plan["capacities"]["value"] == 2
hmi_only = compiler.compile_reads([{"peer": 1, "operation": "multi_get", "properties": [pair_members[1]]}], 1)
assert hmi_only["capacities"]["wire_group"] == 1 and hmi_only["capacities"]["request"] == 6
component = (path / "zehnder_comfoair_read.h").read_text()
assert "read_part_supported(selection[i].read_part)" in component
assert "completed_values(" in component and "copy_descriptor(" in component
assert "while (offset + width" not in component
for required in (
    "if (!result.stored())",
    "store_.commit_group(",
    "store_commit_is_exhausted(result.status)",
    "accepted_ids[cached_indices[i]] = group_ids[i];",
    "if (callback_count != 0 && outcome.status == RmiOutcomeStatus::OK)",
    "if (!accepted[i]) continue;",
    "callbacks_[j].callback(callbacks_[j].context, uint16_t(callback_first + i), accepted_ids[i]);",
    "outcomes_[active->group] = {true, outcome};",
    "mark_local_failure_(outcome, RmiLocalCause::MALFORMED_REPLY, esphome::millis());",
):
    assert required in component, required
assert "++commit_id_" not in component and "uint64_t commit_id_" not in component
print(
    "PASS: selected read-part/result resources, shared-store adoption, checked callback gating, fixed timing and no store/serving wire decoding"
)
