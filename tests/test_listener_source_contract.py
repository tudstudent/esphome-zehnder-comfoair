"""Supplementary source checks for the generic listener lifecycle and cumulative
P1/P4/P5 composition.

Runtime registration, rejection, lifetime, failure, read-listener counting and
no-polling behavior are checked by tests/can_transport_checks.cpp (through
tests/test_can_transport.py), tests/read_host_checks.cpp and tests/test_rmi_read.py
(no-read/empty/all-disabled/enabled and configure-failure configurations). This
script prevents the generic transport seam, P4 root composition, P5 read
listener contribution and retired legacy polling authority from drifting.
"""

from __future__ import annotations

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
COMPONENT = ROOT / "components/zehnder_comfoair_q"
READ_COMPONENT = ROOT / "components/zehnder_comfoair_read"
RETIRED_LEGACY_SYMBOLS = (
    "PollingComponent",
    "request_ids",
    "request_delay",
    "request_interval",
    "request_all_pdos",
    "request_next_pdo_",
    "request_pdo",
    "set_request_ids",
    "set_request_delay",
    "set_update_interval",
)


def require(condition: bool, description: str) -> None:
    """Fail with a concrete contract description when a source invariant breaks."""
    if not condition:
        raise AssertionError(description)


def function_body(source: str, signature: str, next_signature: str) -> str:
    """Return the text between one exact function signature and the next one."""
    require(signature in source, f"missing signature: {signature}")
    body = source.split(signature, 1)[1]
    require(next_signature in body, f"missing following signature: {next_signature}")
    return body.split(next_signature, 1)[0]


def check_transport(header: str, implementation: str) -> None:
    """Check the generic reservation, admission and connect lock contract."""
    require(
        "bool reserve_frame_listeners(std::size_t capacity);" in header,
        "transport must declare the budget reservation API",
    )
    require(
        "bool add_frame_listener(CanFrameListener *listener);" in header,
        "transport must declare checked listener registration",
    )
    require(
        "void add_frame_listener(CanFrameListener *listener);" not in header,
        "the replaced unchecked void registration API must not remain",
    )
    require(
        "listeners_locked_" in header and "listener_capacity_" in header,
        "transport must carry the lock and configured listener budget state",
    )

    connect_body = function_body(
        implementation,
        "bool CanTransport::connect()",
        "bool CanTransport::reserve_frame_listeners(",
    )
    require(
        "listeners_locked_ = true;" in connect_body,
        "connect must lock listener registration",
    )
    require(
        connect_body.index("listeners_locked_ = true;") < connect_body.index("parent_ == nullptr"),
        "connect must lock registration before the unbound failure return",
    )

    reserve_body = function_body(
        implementation,
        "bool CanTransport::reserve_frame_listeners(std::size_t capacity)",
        "bool CanTransport::add_frame_listener(",
    )
    require(
        "listeners_locked_" in reserve_body and "capacity < this->listener_capacity_" in reserve_body,
        "reservation must refuse post-connect changes and shrinking budgets",
    )
    require(
        "listeners_.reserve(capacity)" in reserve_body and "listener_capacity_ = capacity;" in reserve_body,
        "reservation must reserve storage and record the accepted budget",
    )

    add_body = function_body(
        implementation,
        "bool CanTransport::add_frame_listener(CanFrameListener *listener)",
        "esphome::canbus::Error CanTransport::send_data(",
    )
    require(
        "listeners_locked_" in add_body and "listener == nullptr" in add_body,
        "registration must refuse post-connect and null additions",
    )
    require(
        "listeners_.size() >= this->listener_capacity_" in add_body,
        "registration must refuse over-budget additions",
    )
    require(
        "registered == listener" in add_body,
        "registration must refuse duplicate listener pointers",
    )
    require(
        "listeners_.push_back(listener);" in add_body and "return true;" in add_body,
        "accepted registration must append once and report success",
    )


def check_callers(
    trigger: str, root_header: str, root_source: str, codegen: str, read_header: str, read_codegen_init: str, sequence_header: str
) -> None:
    """Check cumulative generic/P4/P5 composition and retired legacy polling."""
    require(
        "add_frame_listener(this)" in trigger and "mark_failed();" in trigger,
        "raw trigger construction must register and propagate failure explicitly",
    )
    require(
        "void setup()" not in trigger,
        "the replaced setup-time raw trigger registration must be removed",
    )
    require(
        "class ZehnderComfoAirQ : public Component, public CanFrameListener" in root_header,
        "the cumulative P4 selected-PDO root must implement CanFrameListener without polling authority",
    )
    require(
        "bool configure_frame_listeners(std::size_t listener_count)" in root_header
        and "this->transport_.reserve_frame_listeners(listener_count)" in root_header
        and "this->transport_.add_frame_listener(this)" in root_header
        and "this->root_listener_registered_ = true;" in root_header,
        "the root must reserve its slot, register itself before connect and record success",
    )
    require(
        "add_frame_listener" not in root_source and "configure_frame_listeners" not in root_source,
        "root setup must not add an internal listener or configure after construction",
    )
    require(
        "root_listener_registered_" in root_source and "mark_failed();" in root_source,
        "root setup must surface a missing pre-connect listener configuration as failure",
    )
    # Legacy active RTR polling/scheduler authority is retired.
    for retired in RETIRED_LEGACY_SYMBOLS:
        require(
            retired not in root_header and retired not in root_source and retired not in codegen,
            f"retired legacy active polling authority remains: {retired}",
        )
    require(
        "listener_count = 1 + len(config.get(CONF_ON_FRAME, [])) + _read_listener_count(CORE.config)" in codegen,
        "codegen must reserve the internal PDO root, each raw on_frame trigger and the optional enabled read listener",
    )
    require(
        "configure_frame_listeners({listener_count})" in codegen and "mark_failed();" in codegen,
        "codegen must emit the reservation/registration failure check",
    )
    require(
        "def _read_listener_count(raw_config):" in codegen
        and "if not isinstance(raw_config, dict):" in codegen
        and "if not isinstance(read_config, dict):" in codegen
        and "if not isinstance(groups, list):" in codegen
        and 'group.get("enabled", True) is True' in codegen
        and "return 1" in codegen
        and "return 0" in codegen,
        "read-listener count must handle no-read/malformed/empty/all-disabled groups robustly",
    )
    require(
        "len(on_pdo)" in codegen and "ZEHNDER_PDO_COMMIT_CALLBACK_CAPACITY" in codegen,
        "on_pdo callbacks stay bounded separately and are not counted as transport listeners",
    )
    # P5 read component contributes at most one listener and propagates failure.
    require(
        "add_frame_listener(this)" in read_header
        and "configured_ = false;" in read_header
        and "if (!configured_ || parent_ == nullptr || !parent_->set_command_sequence_guard(this))" in read_header
        and "mark_failed();" in read_header,
        "read component must configure its one listener before connect and fail closed on refusal",
    )
    require(
        "if (!" in read_codegen_init and "->configure(" in read_codegen_init and "mark_failed();" in read_codegen_init,
        "read codegen must emit configure failure propagation",
    )
    # P5 sequence guard failure is truthful; no colliding fallback sequence.
    require(
        "virtual bool reserve_command_sequence(uint8_t preferred, uint32_t now_ms, uint8_t &sequence) = 0;" in sequence_header,
        "sequence guard must report reservation success with an output sequence",
    )
    require(
        "if (identifier.sequence == 0xFF)\n            return false;" in root_source
        and "if (!sequence_guard_->reserve_command_sequence(preferred, millis(), reserved))" in root_source
        and "return 0xFF;" in root_source,
        "legacy sender must decline transmission when the guard refuses a sequence",
    )
    require(
        "return engine_.sequence_allocator().reserve_legacy(1, preferred, now, sequence);" in read_header,
        "read component must propagate legacy reservation success/failure directly",
    )


def main() -> None:
    """Run the supplementary cumulative listener/lifecycle source checks."""
    header = (COMPONENT / "can_transport.h").read_text(encoding="utf-8")
    implementation = (COMPONENT / "can_transport.cpp").read_text(encoding="utf-8")
    trigger = (COMPONENT / "can_frame_trigger.h").read_text(encoding="utf-8")
    root_header = (COMPONENT / "zehnder_comfoair_q.h").read_text(encoding="utf-8")
    root_source = (COMPONENT / "zehnder_comfoair_q.cpp").read_text(encoding="utf-8")
    codegen = (COMPONENT / "__init__.py").read_text(encoding="utf-8")
    read_header = (READ_COMPONENT / "zehnder_comfoair_read.h").read_text(encoding="utf-8")
    read_codegen_init = (READ_COMPONENT / "__init__.py").read_text(encoding="utf-8")
    sequence_header = (COMPONENT / "command_sequence_guard.h").read_text(encoding="utf-8")

    check_transport(header, implementation)
    check_callers(trigger, root_header, root_source, codegen, read_header, read_codegen_init, sequence_header)
    for path in sorted(READ_COMPONENT.iterdir()):
        if not path.is_file():
            continue
        source = path.read_text(encoding="utf-8")
        for retired in RETIRED_LEGACY_SYMBOLS:
            require(
                retired not in source,
                f"retired legacy symbol remains in P5 read component {path.name}: {retired}",
            )
    print(
        "PASS: generic listener lifecycle, cumulative P4 root and P5 read composition source contract "
        "(supplementary; retired symbols scanned across read component files)"
    )


if __name__ == "__main__":
    main()
