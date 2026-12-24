"""Supplementary source checks for the P1 generic listener lifecycle.

Runtime registration, rejection, lifetime and failure behavior are checked by
tests/can_transport_checks.cpp (through tests/test_can_transport.py) and by
tests/test_startup.py. This script only prevents the generic P1 seam from
drifting toward protocol-specific or phantom internal-listener behavior.
"""

from __future__ import annotations

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
COMPONENT = ROOT / "components/zehnder_comfoair_q"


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


def check_callers(trigger: str, root_header: str, root_source: str, codegen: str) -> None:
    """Check construction-time raw trigger registration and protocol-neutral root codegen."""
    require(
        "add_frame_listener(this)" in trigger and "mark_failed();" in trigger,
        "raw trigger construction must register and propagate failure explicitly",
    )
    require(
        "void setup()" not in trigger,
        "the replaced setup-time raw trigger registration must be removed",
    )
    require(
        "class ZehnderComfoAirQ : public PollingComponent" in root_header
        and "public CanFrameListener" not in root_header,
        "the P1 root must not register itself as an internal listener",
    )
    require(
        "bool configure_frame_listeners(std::size_t capacity)" in root_header
        and "this->transport_.reserve_frame_listeners(capacity)" in root_header,
        "the root must expose the protocol-neutral reserve seam only",
    )
    require(
        "add_frame_listener" not in root_source and "configure_frame_listeners" not in root_source,
        "root setup must not add an internal listener or configure after construction",
    )
    require(
        "listener_count = len(config.get(CONF_ON_FRAME, []))" in codegen,
        "codegen must reserve exactly the configured raw on_frame trigger count",
    )
    require(
        "configure_frame_listeners({listener_count})" in codegen
        and "mark_failed();" in codegen,
        "codegen must emit the reservation failure check",
    )
    require(
        "CORE" not in codegen
        and "zehnder_comfoair_read" not in codegen
        and "command_sequence_guard" not in codegen
        and "on_pdo" not in codegen,
        "generic P1 codegen must not import read state, PDO callbacks or sequence guards",
    )


def main() -> None:
    """Run the supplementary P1 generic listener source checks."""
    header = (COMPONENT / "can_transport.h").read_text(encoding="utf-8")
    implementation = (COMPONENT / "can_transport.cpp").read_text(encoding="utf-8")
    trigger = (COMPONENT / "can_frame_trigger.h").read_text(encoding="utf-8")
    root_header = (COMPONENT / "zehnder_comfoair_q.h").read_text(encoding="utf-8")
    root_source = (COMPONENT / "zehnder_comfoair_q.cpp").read_text(encoding="utf-8")
    codegen = (COMPONENT / "__init__.py").read_text(encoding="utf-8")

    check_transport(header, implementation)
    check_callers(trigger, root_header, root_source, codegen)
    print("PASS: P1 generic listener source contract (supplementary to runtime checks)")


if __name__ == "__main__":
    main()
