import importlib.util
from pathlib import Path

from esphome import automation
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_TRIGGER_ID
from esphome.components.zehnder_comfoair_rmi import ZehnderComfoAirRmi

AUTO_LOAD = ["zehnder_comfoair_rmi"]
ns = cg.esphome_ns.namespace("zehnder_comfoair_q")
ZehnderComfoAirRead = ns.class_("ZehnderComfoAirRead", cg.Component)
ReportedTrigger = ns.class_("ReportedTrigger", automation.Trigger.template(cg.uint16, cg.uint64))
spec = importlib.util.spec_from_file_location("zehnder_read_codegen", Path(__file__).with_name("read_codegen.py"))
compiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compiler)


def validate(config):
    try:
        plan = compiler.compile_reads(config.get("groups", []), config.get("concurrency", 0))
        if plan["groups"] and "rmi_id" not in config:
            raise ValueError("active reader requires canonical rmi_id referencing an explicit RMI owner")
    except (ValueError, TypeError) as error:
        raise cv.Invalid(str(error)) from error
    return config


def validate_timeout(period):
    if period.total_milliseconds != 1000:
        raise cv.Invalid("only 1000ms is supported; request and retention use the same duration")
    return period


CONFIG_SCHEMA = cv.All(validate, cv.Schema({
    cv.GenerateID(): cv.declare_id(ZehnderComfoAirRead),
    cv.Optional("rmi_id"): cv.use_id(ZehnderComfoAirRmi),
    cv.Optional("concurrency", default=0): cv.int_range(min=0, max=3),
    cv.Optional("timeout", default="1000ms"): cv.All(cv.positive_time_period_milliseconds, validate_timeout),
    cv.Optional("groups", default=[]): list,
    cv.Optional("on_reported"): automation.validate_automation({
        cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(ReportedTrigger),
    }),
}).extend(cv.COMPONENT_SCHEMA))


async def to_code(config):
    plan = compiler.compile_reads(config["groups"], config["concurrency"], config["timeout"].total_milliseconds)
    callbacks = config.get("on_reported", [])
    for key, value in plan["capacities"].items():
        if key in ("selection", "group", "cache", "sample", "descriptor", "descriptor_bytes",
                    "bitmap", "bitmap_bytes", "timer_evaluation", "timer_evaluation_bytes", "log", "log_bytes"):
            cg.add_define(f"ZEHNDER_READ_{key.upper()}_CAPACITY", value)
    cg.add_define("ZEHNDER_READ_CALLBACK_CAPACITY", len(callbacks))
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    if plan["groups"]:
        parent = await cg.get_variable(config["rmi_id"])
        cg.add(var.set_parent(parent))
    cg.add(cg.RawStatement(f"if (!{var}->set_timeout_ms({config['timeout'].total_milliseconds})) {var}->mark_failed();"))
    selections = []
    for item in plan["selections"]:
        if item["kind"] == "log":
            selections.append("zehnder_comfoair_q::ReadSelection::for_log({%d,zehnder_comfoair_q::LogOperation::%s,%d},%d,%s,%s)" % (
                item["peer"], "RECORD" if item["operation"]=="log_record" else "COUNT",item["index"],item["text_capacity"],str(item["cache"]).lower(),str(item["expose"]).lower()))
        elif item["kind"] == "timer_evaluation":
            selections.append("zehnder_comfoair_q::ReadSelection::for_timer_evaluation({%d,%d,%d},%s,%s)" % (
                item["peer"], item["subunit"], item["index"], str(item["cache"]).lower(), str(item["expose"]).lower()))
        elif item["kind"] == "error_bitmap":
            selections.append("zehnder_comfoair_q::ReadSelection::for_error_bitmap(%d,%s,%s)" % (
                item["peer"], str(item["cache"]).lower(), str(item["expose"]).lower()))
        else:
            selections.append("zehnder_comfoair_q::ReadSelection::for_property({%d,%d,%d,%d},static_cast<zehnder_comfoair_q::Representation>(%d),%d,%s,%s,static_cast<zehnder_comfoair_q::RmiGetType>(%d),zehnder_comfoair_q::ReadObligation::%s)" % (
                item["peer"], item["unit"], item["subunit"], item["property"], item["selector"],
                item["text_capacity"], str(item["cache"]).lower(), str(item["expose"]).lower(), item["read_part"], item["obligation"]))
    groups = ["{%d,%d,%d,%s}" % (item["peer"], item["first"], item["count"], str(item["multi_get"]).lower()) for item in plan["groups"]]
    cg.add(cg.RawStatement(f"if (!{var}->configure(std::vector<zehnder_comfoair_q::ReadSelection>{{{','.join(selections)}}},"
                           f"std::vector<zehnder_comfoair_q::ReadGroup>{{{','.join(groups)}}})) {var}->mark_failed();"))
    if callbacks:
        cg.add_global(cg.RawStatement('#include "esphome/components/zehnder_comfoair_read/reported_serving.h"'))
        cg.add_global(cg.RawStatement('#include "esphome/components/zehnder_comfoair_read/reported_version_serving.h"'))
    for conf in callbacks:
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(trigger, [(cg.uint16, "index"), (cg.uint64, "commit_id")], conf)
