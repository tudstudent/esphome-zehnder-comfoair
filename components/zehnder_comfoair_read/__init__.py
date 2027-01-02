from __future__ import annotations

import importlib
import importlib.util
from pathlib import Path
from typing import NotRequired, TypedDict

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.const import CONF_ID, CONF_TRIGGER_ID
from esphome.core import ID, TimePeriod
from esphome.types import ConfigType


class _ValidatedReadConfig(TypedDict):
    """Validated read component configuration consumed by code generation."""

    id: ID
    zehnder_id: ID
    concurrency: int
    timeout: TimePeriod
    groups: list[dict[str, object]]
    on_reported: NotRequired[list[ConfigType]]


_q_component = importlib.import_module("esphome.components.zehnder_comfoair_q")
ZehnderComfoAirQ = _q_component.ZehnderComfoAirQ
DEPENDENCIES = ["zehnder_comfoair_q"]
ns = cg.esphome_ns.namespace("zehnder_comfoair_q")
ZehnderComfoAirRead = ns.class_("ZehnderComfoAirRead", cg.Component)
ReportedTrigger = ns.class_("ReportedTrigger", automation.Trigger.template(cg.uint16, cg.uint64))
spec = importlib.util.spec_from_file_location("zehnder_read_codegen", Path(__file__).with_name("read_codegen.py"))
if spec is None or spec.loader is None:
    raise RuntimeError("could not load read_codegen.py")
compiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compiler)


def validate(config: ConfigType) -> ConfigType:
    """Fill supported read defaults and validate the configured read groups."""
    config.setdefault("concurrency", 0)
    config.setdefault("timeout", "1000ms")
    config.setdefault("groups", [])
    try:
        compiler.compile_reads(config["groups"], config["concurrency"])
    except (ValueError, TypeError) as error:
        raise cv.Invalid(str(error)) from error
    return config


def validate_timeout(period: TimePeriod) -> TimePeriod:
    """Require the single supported 1000 ms read timeout period."""
    if period.total_milliseconds != 1000:
        raise cv.Invalid("only 1000ms is supported; request and retention use the same duration")
    return period


CONFIG_SCHEMA = cv.All(
    validate,
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(ZehnderComfoAirRead),
            cv.Required("zehnder_id"): cv.use_id(ZehnderComfoAirQ),
            cv.Optional("concurrency"): cv.int_range(min=0, max=3),
            cv.Optional("timeout"): cv.All(cv.positive_time_period_milliseconds, validate_timeout),
            cv.Optional("groups"): list,
            cv.Optional("on_reported"): automation.validate_automation(
                {
                    cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(ReportedTrigger),
                }
            ),
        }
    ).extend(cv.COMPONENT_SCHEMA),
)


async def to_code(config: _ValidatedReadConfig) -> None:
    """Emit C++ definitions, component wiring and optional reported callbacks."""
    plan = compiler.compile_reads(config["groups"], config["concurrency"], config["timeout"].total_milliseconds)
    callbacks = config.get("on_reported", [])
    for key, value in plan["capacities"].items():
        cg.add_define(f"ZEHNDER_READ_{key.upper()}_CAPACITY", value)
    cg.add_define("ZEHNDER_READ_CALLBACK_CAPACITY", len(callbacks))
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    parent = await cg.get_variable(config["zehnder_id"])
    cg.add(var.set_parent(parent))
    cg.add(cg.RawStatement(f"if (!{var}->set_timeout_ms({config['timeout'].total_milliseconds})) {var}->mark_failed();"))
    selections = []
    for item in plan["selections"]:
        selections.append(
            "{{" + f"{item['peer']},{item['unit']},{item['subunit']},{item['property']}" + "},"
            f"static_cast<zehnder_comfoair_q::Representation>({item['selector']}),"
            f"{item['text_capacity']},{str(item['cache']).lower()},{str(item['expose']).lower()},"
            f"static_cast<zehnder_comfoair_q::RmiGetType>({item['read_part']})" + "}"
        )
    groups = [f"{{{item['peer']},{item['first']},{item['count']},{str(item['multi_get']).lower()}}}" for item in plan["groups"]]
    cg.add(
        cg.RawStatement(
            f"if (!{var}->configure(std::vector<zehnder_comfoair_q::ReadSelection>{{{','.join(selections)}}},"
            f"std::vector<zehnder_comfoair_q::ReadGroup>{{{','.join(groups)}}})) {var}->mark_failed();"
        )
    )
    if callbacks:
        cg.add_global(cg.RawStatement('#include "esphome/components/zehnder_comfoair_read/reported_serving.h"'))
    for conf in callbacks:
        trigger_id = conf[CONF_TRIGGER_ID]
        if not isinstance(trigger_id, ID):
            raise TypeError("on_reported requires a declared trigger ID")
        trigger = cg.new_Pvariable(trigger_id, var)
        await automation.build_automation(trigger, [(cg.uint16, "index"), (cg.uint64, "commit_id")], conf)
