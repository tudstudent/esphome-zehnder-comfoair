"""Small read-part/timing configuration checks; no protocol execution."""
import importlib.util
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
path = ROOT / "components/zehnder_comfoair_read"
spec = importlib.util.spec_from_file_location("read_config", path / "read_codegen.py")
compiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compiler)

def member(part="actual"):
    return dict(profile="comfoair", unit=28, subunit=1, property=3, read_part=part, cache=True)

for part, flag in (("actual", 0x10), ("range", 0x20), ("step", 0x40)):
    plan = compiler.compile_reads([dict(peer=1, properties=[member(part)])], 1)
    assert plan["selections"][0]["read_part"] == flag
    assert plan["capacities"]["reply"] == (2 if part == "actual" else 8)
    assert plan["capacities"]["value"] == (1 if part == "actual" else 4)
    assert plan["capacities"]["cache"] == (1 if part == "actual" else 0)
    assert plan["capacities"]["descriptor"] == (0 if part == "actual" else 1)

# The accepted facts establish ACTUAL, RANGE and STEP individually. Formable wire
# flags do not grant a combined request for the selected API.
for unsupported in ("range_step", "range+step", "range|step"):
    try:
        compiler.compile_reads([dict(peer=1, properties=[member(unsupported)])], 1)
    except ValueError as error:
        assert "read_part must be actual, range or step" in str(error)
    else:
        raise AssertionError("unestablished combined request part accepted: " + unsupported)

separate = compiler.compile_reads([dict(peer=1, properties=[member("range")]),
                                   dict(peer=1, properties=[member("step")])], 1)
assert [item["read_part"] for item in separate["selections"]] == [0x20, 0x40]
assert separate["capacities"]["descriptor"] == 2

mixed = compiler.compile_reads([dict(peer=1, properties=[member()]), dict(peer=1, properties=[member("range")])], 1)
assert mixed["capacities"]["cache"] == 1 and mixed["capacities"]["descriptor"] == 1
empty = compiler.compile_reads([], 0)
assert all(value == 0 for value in empty["capacities"].values())
for duration in (0, 999, 1001, 2000, 0x80000000, True):
    try:
        compiler.compile_reads([], 0, duration)
    except ValueError as error:
        assert "request and retention" in str(error)
    else:
        raise AssertionError("unsupported duration accepted")
text = dict(profile="comfoair", unit=26, subunit=1, property=4, read_part="range", text_capacity=16)
try:
    compiler.compile_reads([dict(peer=1, properties=[text])], 1)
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
codegen = (path / "read_codegen.py").read_text()
assert "range_step" not in codegen
component = (path / "zehnder_comfoair_read.h").read_text()
assert "read_part_supported(selection[i].read_part)" in component
assert "completed_values(" in component and "copy_descriptor(" in component
assert "while (offset + width" not in component
for required in (
    "if (!result.stored())",
    "store_commit_is_exhausted(result.status)",
    "accepted_ids[i] = result.commit_id;",
    "if (!accepted[i]) continue;",
    "callbacks_[j].callback(callbacks_[j].context, uint16_t(callback_first + i), accepted_ids[i]);",
    "outcomes_[active->group] = {true, outcome};",
    "mark_local_failure_(outcome, RmiLocalCause::MALFORMED_REPLY);",
):
    assert required in component, required
assert "++commit_id_" not in component and "uint64_t commit_id_" not in component
print("PASS: selected read-part/result resources, shared-store adoption, checked callback gating, fixed timing and no store/serving wire decoding")
