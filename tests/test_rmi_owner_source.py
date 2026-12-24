"""Ordinary ownership/configuration source contract; no protocol execution."""
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
read = ROOT / "components/zehnder_comfoair_read"
common = ROOT / "components/zehnder_comfoair_rmi"
reader = (read / "zehnder_comfoair_read.h").read_text()
owner = (common / "zehnder_comfoair_rmi.h").read_text()
command = (ROOT / "components/zehnder_comfoair_command/zehnder_comfoair_command.h").read_text()
assert "RmiEngine<" not in command and "CanFrameListener" not in command
assert "RmiConsumerKind::READ" in reader and "RmiConsumerKind::COMMAND" in command
assert "on_rmi_started" in reader and "on_rmi_started" in command and "on_rmi_completed" in owner
assert "copy_requested" in command and "consume_outcome" in command
assert "RmiEngine<" not in reader and "CanFrameListener" not in reader and "CommandSequenceGuard" not in reader
assert owner.count("RmiEngine<") == 1 and "public CanFrameListener" in owner and "CommandSequenceGuard" not in owner
assert "completed_values(" in owner and "peek_outcome(" in owner and "if (!consumed) break" in owner
assert "allocate_transaction_" in owner and "uint32_t transaction_" not in reader
assert reader.index("*slot = {true, transaction, group_index}") < reader.index("parent_->start_get_")
assert 'cv.Optional("rmi_id")' in (read / "__init__.py").read_text()
assert 'AUTO_LOAD = ["zehnder_comfoair_rmi"]' in (read / "__init__.py").read_text()
assert 'plan["groups"] and "rmi_id" not in config' in (read / "__init__.py").read_text()
assert '"zehnder_id"' not in (read / "__init__.py").read_text()
for name in ("representation.h", "rmi_read.h", "read_engine.h", "read_sequences.h", "read_value.h", "read_timing.h"):
    assert not (read / name).exists()
assert (common / "rmi_timing.h").read_text().count("READ_TIMEOUT_MS = 1000") == 1
print("PASS: sole used common engine/listener/identifier owner; canonical read composition and retained typed results")
