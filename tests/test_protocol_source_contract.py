"""Supplementary source-contract check for the shared protocol adoption.

This script is not runtime or codec proof. It guards the structural removal and
replacement requirements: one shared representation authority, migrated sender
identifier construction, the shared P3 store and selected PDO receive path using
the shared representation codec without the removed legacy decoder or packer,
and no transplanted read-execution or unused-helper implementation.
"""

from __future__ import annotations

from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
COMPONENT = ROOT / "components/zehnder_comfoair_q"


def main() -> None:
    """Run supplementary structural checks, failing by AssertionError on contract drift."""
    assert not (COMPONENT / "pdo_decode.h").exists(), "replaced private PDO decoder remains"
    header = (COMPONENT / "zehnder_comfoair_q.h").read_text(encoding="utf-8")
    source = (COMPONENT / "zehnder_comfoair_q.cpp").read_text(encoding="utf-8")
    raw_store = (COMPONENT / "raw_state_store.h").read_text(encoding="utf-8")
    pipeline = (COMPONENT / "pdo_pipeline.h").read_text(encoding="utf-8")
    serving = (COMPONENT / "pdo_serving.h").read_text(encoding="utf-8")
    airflow = (COMPONENT / "airflow_constraints.h").read_text(encoding="utf-8")
    representation = (COMPONENT / "representation.h").read_text(encoding="utf-8")
    rmi = (COMPONENT / "rmi_codec.h").read_text(encoding="utf-8")

    for legacy in ("PdoType", "PdoValue", "decode_pdo_value", "pdo_type_size", "pdo_decode.h"):
        for name, text in (
            ("component header", header),
            ("component source", source),
            ("raw state store", raw_store),
            ("PDO pipeline", pipeline),
            ("PDO serving", serving),
            ("airflow constraints", airflow),
        ):
            assert legacy not in text, f"legacy decoder symbol remains in {name}: {legacy}"
    assert "get_command_can_id_" not in header, "removed command identifier packer declaration remains"
    assert "get_command_can_id_" not in source, "removed command identifier packer implementation remains"

    assert '#include "representation.h"' in raw_store
    assert '#include "representation.h"' in pipeline
    assert pipeline.count("decode_representation(") == 1, "the selected pipeline owns the one shared decode"
    assert "decode_representation(" not in source
    assert "decode_representation(" not in serving
    assert "get_command_next_sequence_number_()" in source
    assert "make_rmi_identifier(identifier, can_id)" in source

    for unused in (
        "encode_representation",
        "rmi_ids_correlate",
        "make_rmi_response_expectation",
        "RMI_CORRELATION_MASK",
    ):
        assert unused not in representation, f"unused helper transplanted into representation: {unused}"
        assert unused not in rmi, f"unused helper transplanted into RMI codec: {unused}"

    assert "DecodeContext" not in representation, "obsolete duplicate BOOL context remains"
    assert "data[0] != 0 ? 1 : 0" in representation
    for name, text in (("representation.h", representation), ("rmi_codec.h", rmi)):
        includes = [line.strip() for line in text.splitlines() if line.strip().startswith("#include")]
        assert not any("esphome" in line.lower() for line in includes), f"{name} includes ESPHome"
        assert not any("read/" in line or "zehnder_comfoair_read" in line for line in includes), (
            f"{name} includes a read-layer header"
        )
        assert "ZEHNDER_READ_" not in text, f"{name} imports selected read capacity macros"
    assert "RmiEngine" not in rmi and "ReportedStore" not in rmi
    assert "RmiOutcome" not in rmi and "RmiSession" not in rmi
    assert "RMI_MAX_MULTI_GET_ITEMS" not in rmi and "RMI_MAX_MULTI_GET_GROUPS" not in rmi

    ci = (ROOT / ".github/workflows/ci.yml").read_text(encoding="utf-8")
    for script in (
        "tests/test_pdo_decode.py",
        "tests/test_protocol_declarations.py",
        "tests/test_protocol_source_contract.py",
    ):
        assert script in ci, f"CI does not run {script}"
    print("PASS: shared protocol source contract (supplementary to codec/runtime checks)")


if __name__ == "__main__":
    main()
