import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.components import select
from esphome.const import CONF_ID
from . import ZehnderComfoAirCommand,ns,plan_for
DEPENDENCIES=["zehnder_comfoair_command"]
CommandSelect=ns.class_("CommandSelect",select.Select,cg.Component)
CONFIG_SCHEMA=select.select_schema(CommandSelect).extend({
    cv.Required("command_id"): cv.use_id(ZehnderComfoAirCommand),
    cv.Required("target_key"): cv.string_strict,
    cv.Optional("binding",default="property"): cv.one_of("property","timer_level","timer_profile","balance"),
    cv.Required("options"): cv.ensure_list(cv.string_strict),
    cv.Required("values"): cv.ensure_list(cv.int_range(min=0,max=255)),
    cv.Optional("restore_value",default=False): cv.boolean,
    cv.Optional("publish_on_accept",default=True): cv.boolean,
    cv.Optional("initial_option"): cv.string_strict,
    cv.Optional("guard"): cv.returning_lambda,
}).extend(cv.COMPONENT_SCHEMA)

def validate_binding(config):
    plan=plan_for(fv.full_config.get()["zehnder_comfoair_command"])
    binding=config["binding"]
    if binding=="balance":
        matches=[x for x in plan["programs"] if x["key"]==config["target_key"] and x["kind"]=="balance"]
        minimum,maximum=0,2
    else:
        matches=[x for x in plan["selections"] if x["key"]==config["target_key"]]
        if matches:
            row=matches[0]
            if binding=="property" and (row["kind"]!="property" or row["selector"]!=1): matches=[]
            if binding!="property" and (row["kind"]!="timer" or (row["subunit"],row["property"])!=((1,1) if binding=="timer_level" else (3,1))): matches=[]
            minimum,maximum=row["minimum"],row["maximum"]
    if len(matches)!=1: raise cv.Invalid("select binding must match its actual selected typed target/program")
    if len(config["values"])!=len(config["options"]) or not config["options"]: raise cv.Invalid("one typed value per option required")
    if any(not minimum<=value<=maximum for value in config["values"]): raise cv.Invalid("option outside actual selected domain")
    if config.get("initial_option",config["options"][0]) not in config["options"]: raise cv.Invalid("initial option not configured")
    return config
FINAL_VALIDATE_SCHEMA=validate_binding

async def to_code(config):
    cg.add_global(cg.RawStatement('#include "esphome/components/zehnder_comfoair_command/command_select.h"'))
    var=cg.new_Pvariable(config[CONF_ID]); await cg.register_component(var,config)
    await select.register_select(var,config,options=config["options"])
    cg.add(var.set_binding(cg.RawExpression('zehnder_comfoair_q::SelectCommandKind::'+config["binding"].upper())))
    cg.add(var.set_target_key(config["target_key"]))
    cg.add(var.set_parent(await cg.get_variable(config["command_id"])))
    cg.add(var.set_values(config["values"]))
    cg.add(var.set_restore_value(config["restore_value"]))
    cg.add(var.set_publish_on_accept(config["publish_on_accept"]))
    cg.add(var.set_initial_index(config["options"].index(config.get("initial_option",config["options"][0]))))
    if "guard" in config: cg.add(var.set_guard(await cg.process_lambda(config["guard"],[(cg.uint8,"value")],return_type=cg.bool_)))
