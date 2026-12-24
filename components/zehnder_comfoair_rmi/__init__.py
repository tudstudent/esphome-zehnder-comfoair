"""One optional execution owner, sized by its actual selected read and command consumers."""
import importlib.util
from pathlib import Path

import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.const import CONF_ID
from esphome.core import CORE, AutoLoad

# AUTO_LOAD may provide canonical headers only; explicit owners still require their root ID.
ns = cg.esphome_ns.namespace("zehnder_comfoair_q")
ZehnderComfoAirRmi = ns.class_("ZehnderComfoAirRmi", cg.Component)


def read_plan(config):
    path = Path(__file__).parent.parent / "zehnder_comfoair_read/read_codegen.py"
    spec = importlib.util.spec_from_file_location("rmi_read_requirements", path)
    compiler = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(compiler)
    return compiler.compile_reads(config.get("groups", []), config.get("concurrency", 0), 1000)


def command_plan(config):
    path = Path(__file__).parent.parent / "zehnder_comfoair_command/command_codegen.py"
    spec = importlib.util.spec_from_file_location("rmi_command_requirements", path)
    compiler = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(compiler)
    return compiler.compile_commands(config.get("properties", {}), config.get("concurrency"), config.get("outcome_capacity"), config.get("timers"), config.get("programs"), config.get("ui_timer_consumers"), config.get("controller_actions"))


def execution_plan(config, full):
    read_config = full.get("zehnder_comfoair_read", {})
    command_config = full.get("zehnder_comfoair_command", {})
    reads = read_plan(read_config)
    commands = command_plan(command_config)
    has_auto = any(row["kind"] == "auto" for row in commands["programs"])
    has_fan_burst = any(str(item.get("id")) == "comfoair_fan" for item in full.get("fan", []))
    if has_auto and has_fan_burst and commands["concurrency"] < 3:
        raise cv.Invalid("actual fan Auto delegation plus speed intent requires three command starts; no silent clamp")
    if reads["groups"] and str(read_config.get("rmi_id")) != str(config[CONF_ID]):
        raise cv.Invalid("active read client must reference this common owner")
    if commands["selections"] and str(command_config.get("rmi_id")) != str(config[CONF_ID]):
        raise cv.Invalid("active command client must reference this common owner")
    if not reads["groups"] and not commands["selections"]:
        raise cv.Invalid("explicit RMI owner has no active read or command consumer")
    peers = set()
    peers.update(group["peer"] for group in reads["groups"])
    peers.update(item["peer"] for item in commands["selections"])
    for peer in peers:
        read_work = min(reads["capacities"]["session"], sum(group["peer"] == peer for group in reads["groups"]))
        command_work = min(commands["concurrency"], sum(item["peer"] == peer for item in commands["selections"]))
        if read_work + command_work > 4:
            raise cv.Invalid("configured read/command concurrency exceeds shared peer capacity; no silent clamp")
    capacities = dict(reads["capacities"])
    capacities.update(session=reads["capacities"]["session"] + commands["concurrency"],
        read_session=reads["capacities"]["session"], command_session=commands["concurrency"],
        consumer=int(bool(reads["groups"])) + int(bool(commands["selections"])),
        destination=len(peers), request=max(capacities["request"], commands["request"]))
    return capacities


def validate_used(config):
    if isinstance(config, AutoLoad):
        return config
    execution_plan(config, fv.full_config.get())
    return config


def owner_schema(config):
    from esphome.components.zehnder_comfoair_q import ZehnderComfoAirQ

    return cv.Schema({
        cv.GenerateID(): cv.declare_id(ZehnderComfoAirRmi),
        cv.Required("zehnder_id"): cv.use_id(ZehnderComfoAirQ),
    }).extend(cv.COMPONENT_SCHEMA)(config)


def CONFIG_SCHEMA(config):
    # ESPHome's standard AutoLoad marker loads canonical library headers without
    # declaring a component ID or allocating a runtime execution owner.
    if isinstance(config, AutoLoad):
        return config
    return owner_schema(config)


FINAL_VALIDATE_SCHEMA = validate_used


async def to_code(config):
    if isinstance(config, AutoLoad):
        return
    cg.add_define("USE_ZEHNDER_COMFOAIR_RMI_OWNER")
    capacities = execution_plan(config, CORE.config)
    for key in ("session", "read_session", "command_session", "consumer", "destination", "reply", "request", "batch", "wire_group", "text", "value"):
        cg.add_define(f"ZEHNDER_RMI_{key.upper()}_CAPACITY", capacities[key])
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    parent = await cg.get_variable(config["zehnder_id"])
    cg.add(cg.RawStatement(f"if (!{var}->set_parent({parent})) {var}->mark_failed();"))
