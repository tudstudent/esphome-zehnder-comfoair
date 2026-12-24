import importlib.util
from pathlib import Path
from esphome import automation
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_TRIGGER_ID
from esphome.core import CORE
from esphome.components.zehnder_comfoair_rmi import ZehnderComfoAirRmi

AUTO_LOAD = ["zehnder_comfoair_rmi"]
ns = cg.esphome_ns.namespace("zehnder_comfoair_q")
ZehnderComfoAirCommand = ns.class_("ZehnderComfoAirCommand", cg.Component)
CommandOutcomeTrigger = ns.class_("CommandOutcomeTrigger", automation.Trigger.template(cg.uint32))
ProgramOutcomeTrigger = ns.class_("ProgramOutcomeTrigger", automation.Trigger.template(cg.uint32))
spec = importlib.util.spec_from_file_location("command_selection", Path(__file__).with_name("command_codegen.py"))
compiler = importlib.util.module_from_spec(spec)
spec.loader.exec_module(compiler)


def plan_for(config):
    return compiler.compile_commands(config.get("properties", {}), config.get("concurrency"), config.get("outcome_capacity"),
        config.get("timers"), config.get("programs"), config.get("ui_timer_consumers"), config.get("controller_actions"))


def validate(config):
    try:
        plan = plan_for(config)
        if plan["selections"] and "rmi_id" not in config: raise ValueError("active command client requires canonical rmi_id")
    except (ValueError,TypeError) as error: raise cv.Invalid(str(error)) from error
    return config


CONFIG_SCHEMA = cv.All(validate, cv.Schema({
    cv.GenerateID(): cv.declare_id(ZehnderComfoAirCommand),
    cv.Optional("rmi_id"): cv.use_id(ZehnderComfoAirRmi),
    cv.Optional("concurrency"): cv.int_range(min=0,max=4),
    cv.Optional("outcome_capacity"): cv.int_range(min=0),
    cv.Optional("properties",default={}): dict,
    cv.Optional("timers",default={}): dict,
    cv.Optional("controller_actions",default={}): dict,
    cv.Optional("programs",default={}): dict,
    cv.Optional("ui_timer_consumers",default={}): dict,
    cv.Optional("on_outcome"): automation.validate_automation({cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(CommandOutcomeTrigger)}),
    cv.Optional("on_program_outcome"): automation.validate_automation({cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(ProgramOutcomeTrigger)}),
}).extend(cv.COMPONENT_SCHEMA))


def count_auto(value):
    if isinstance(value,dict): return int("zehnder_comfoair_command.auto" in value)+sum(count_auto(v) for v in value.values())
    if isinstance(value,list): return sum(count_auto(v) for v in value)
    return 0


async def to_code(config):
    plan=plan_for(config)
    cg.add_define("ZEHNDER_COMMAND_SELECTION_CAPACITY",len(plan["selections"]))
    cg.add_define("ZEHNDER_COMMAND_OUTCOME_CAPACITY",plan["outcomes"])
    cg.add_define("ZEHNDER_COMMAND_PROGRAM_CAPACITY",len(plan["programs"]))
    cg.add_define("ZEHNDER_COMMAND_PROGRAM_CHILD_CAPACITY",plan["children"])
    selects=[x for x in CORE.config.get("select",[]) if x.get("platform")=="zehnder_comfoair_command"]
    timer_ui=any(x["ui_consumer"] for x in plan["selections"])
    cg.add_define("ZEHNDER_COMMAND_CALLBACK_CAPACITY",len(config.get("on_outcome",[]))+sum(x.get("binding","property")!="balance" for x in selects)+int(timer_ui))
    cg.add_define("ZEHNDER_COMMAND_PROGRAM_CALLBACK_CAPACITY",len(config.get("on_program_outcome",[]))+sum(x.get("binding")=="balance" for x in selects)+count_auto(CORE.config))
    var=cg.new_Pvariable(config[CONF_ID]); await cg.register_component(var,config)
    if plan["selections"]: cg.add(var.set_parent(await cg.get_variable(config["rmi_id"])))
    rows=[]
    for item in plan["selections"]:
        if item["kind"]=="property":
            target='zehnder_comfoair_q::CommandTarget::property({%d,%d,%d,%d})' % (item["peer"],item["unit"],item["subunit"],item["property"])
            permission="FILTER_REQUEST_ONLY" if item["request_only"] else "CONTROL"
        elif item["kind"]=="controller_action":
            action=item["action"].upper()
            target='zehnder_comfoair_q::CommandTarget::controller_action({%d,zehnder_comfoair_q::ControllerAction::%s})' % (item["peer"],action)
            permission="EXPLICIT_CONTROLLER_MUTATION"
        else:
            target='zehnder_comfoair_q::CommandTarget::timer({%d,%d,%d})' % (item["peer"],item["subunit"],item["property"])
            permission="TIMER_SERVER_CHECK"
        rows.append('{%s,%s,static_cast<zehnder_comfoair_q::Representation>(%d),%d,%d,zehnder_comfoair_q::CommandPermission::%s,%s}' % (
            cg.safe_exp(item["key"]),target,item["selector"],item["minimum"],item["maximum"],permission,"true" if item["ui_consumer"] else "false"))
    cg.add(cg.RawStatement(f"if (!{var}->configure(std::vector<zehnder_comfoair_q::CommandSelection>{{{','.join(rows)}}})) {var}->mark_failed();"))
    rows=[]
    for item in plan["programs"]:
        indices=item["indices"]+[0]*(3-len(item["indices"]))
        rows.append('{%s,zehnder_comfoair_q::ProgramKind::%s,%d,%d,%d,%d,%d}' % (cg.safe_exp(item["key"]),item["kind"].upper(),item["first"],item["count"],*indices))
    cg.add(cg.RawStatement(f"if (!{var}->configure_programs(std::vector<zehnder_comfoair_q::ProgramDefinition>{{{','.join(rows)}}})) {var}->mark_failed();"))
    if timer_ui: cg.add(cg.RawStatement(f"if (!{var}->enable_timer_ui_consumer()) {var}->mark_failed();"))
    for field in ("on_outcome","on_program_outcome"):
        for conf in config.get(field,[]):
            trigger=cg.new_Pvariable(conf[CONF_TRIGGER_ID],var)
            await automation.build_automation(trigger,[(cg.uint32,"handle")],conf)


AutoProgramAction=ns.class_("AutoProgramAction",automation.Action,cg.Component)
@automation.register_action("zehnder_comfoair_command.auto",AutoProgramAction,cv.Schema({
    cv.Required("command_id"): cv.use_id(ZehnderComfoAirCommand),
    cv.Required("program_key"): cv.string_strict,
    cv.Required("then"): automation.validate_action_list,
}).extend(cv.COMPONENT_SCHEMA), synchronous=False)
async def auto_to_code(config,action_id,template_arg,args):
    if args: raise cv.Invalid("fixed Auto scope is an explicit no-argument application action")
    cg.add_global(cg.RawStatement('#include "esphome/components/zehnder_comfoair_command/auto_action.h"'))
    var=cg.new_Pvariable(action_id,await cg.get_variable(config["command_id"]),config["program_key"])
    await cg.register_component(var,config)
    actions=await automation.build_action_list(config["then"],cg.TemplateArguments(cg.uint32),[(cg.uint32,"token")])
    cg.add(var.add_actions(actions))
    return var
