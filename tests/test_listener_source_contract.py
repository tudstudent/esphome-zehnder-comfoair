"""Ordinary source/API check only; no bus execution or message construction."""
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
path = ROOT / "components/zehnder_comfoair_q"
transport = (path / "can_transport.cpp").read_text()
trigger = (path / "can_frame_trigger.h").read_text()
codegen = (path / "__init__.py").read_text()
assert "listeners_locked_ = true" in transport
assert "reserve_frame_listeners" in transport and "listener_capacity_" in transport
assert "registered == listener" in transport and "listener == nullptr" in transport
assert "!parent_->add_frame_listener(this)" in trigger
assert "configure_frame_listeners" in codegen
if not (ROOT / "components/zehnder_comfoair_read").exists():
    assert 'listener_count = len(config.get(CONF_ON_FRAME, [])) + 1' in codegen
    assert "zehnder_comfoair_read" not in codegen
    assert not (path / "command_sequence_guard.h").exists()
print("PASS: generic listener source/API contract (no runtime assertion)")
