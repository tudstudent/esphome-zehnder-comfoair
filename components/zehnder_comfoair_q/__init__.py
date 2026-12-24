import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import canbus
from esphome.components.canbus import (
    CONF_CAN_ID,
    CONF_CAN_ID_MASK,
    CONF_CANBUS_ID,
    CONF_ON_FRAME,
    CONF_REMOTE_TRANSMISSION_REQUEST,
    CONF_USE_EXTENDED_ID,
    CanbusComponent,
    CanSpeed,
)
from esphome.const import CONF_ID, CONF_TRIGGER_ID

DEPENDENCIES = ["canbus"]

zehnder_comfoair_q_ns = cg.esphome_ns.namespace("zehnder_comfoair_q")
ZehnderComfoAirQ = zehnder_comfoair_q_ns.class_("ZehnderComfoAirQ", cg.Component)
# Raw receive automation on the component transport, not the physical canbus.
CanFrameTrigger = zehnder_comfoair_q_ns.class_(
    "CanFrameTrigger",
    automation.Trigger.template(cg.std_vector.template(cg.uint8), cg.uint32, cg.bool_),
    cg.Component,
)

# we don't use UPDATE_INTERVAL as it's only the requests we send, but updates can come in any time (if the value changes)
CONF_REQUEST_INTERVAL = "request_interval"
CONF_REQUEST_IDS = "request_ids"
CONF_REQUEST_DELAY = "request_delay"
CONF_REQUEST_LOCAL_NODE_ID = "local_node_id"


CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(ZehnderComfoAirQ),
            cv.GenerateID(CONF_CANBUS_ID): cv.use_id(CanbusComponent),
            cv.Optional(CONF_REQUEST_INTERVAL, default="1h"): cv.update_interval,
            cv.Optional(CONF_REQUEST_IDS, default={}): cv.ensure_list(
                cv.int_range(min=0, max=0x3ff),
            ),
            cv.Optional(CONF_REQUEST_DELAY, default="100ms"): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_REQUEST_LOCAL_NODE_ID, default=0x2a): cv.int_range(min=0x01, max=0x3f),
            cv.Optional(CONF_ON_FRAME): automation.validate_automation(
                {
                    cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(CanFrameTrigger),
                    cv.Required(CONF_CAN_ID): cv.int_range(min=0, max=0x1FFFFFFF),
                    cv.Optional(CONF_CAN_ID_MASK, default=0x1FFFFFFF): cv.int_range(
                        min=0, max=0x1FFFFFFF
                    ),
                    cv.Optional(CONF_USE_EXTENDED_ID, default=False): cv.boolean,
                    cv.Optional(CONF_REMOTE_TRANSMISSION_REQUEST): cv.boolean,
                },
                # Same standard/extended identifier rule as canbus on_frame.
                canbus.validate_id,
            ),
        }
    )
)


async def to_code(config):
    # also set CAN bus parameters here (since they're fixed anyway)
    parent = await cg.get_variable(config[CONF_CANBUS_ID])
    cg.add(parent.set_use_extended_id(True))
    cg.add(parent.set_bitrate(CanSpeed.CAN_50KBPS))

    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_parent(parent))
    listener_count = len(config.get(CONF_ON_FRAME, []))
    cg.add(
        cg.RawStatement(
            f"if (!{var}->configure_frame_listeners({listener_count})) {var}->mark_failed();"
        )
    )
    cg.add(var.set_update_interval(config[CONF_REQUEST_INTERVAL]))
    cg.add(var.set_request_ids(config[CONF_REQUEST_IDS]))
    cg.add(var.set_request_delay(config[CONF_REQUEST_DELAY]))
    cg.add(var.set_local_node_id(config[CONF_REQUEST_LOCAL_NODE_ID]))

    for conf in config.get(CONF_ON_FRAME, []):
        trigger = cg.new_Pvariable(
            conf[CONF_TRIGGER_ID],
            var.get_transport(),
            conf[CONF_CAN_ID],
            conf[CONF_CAN_ID_MASK],
            conf[CONF_USE_EXTENDED_ID],
        )
        if CONF_REMOTE_TRANSMISSION_REQUEST in conf:
            cg.add(
                trigger.set_remote_transmission_request(
                    conf[CONF_REMOTE_TRANSMISSION_REQUEST]
                )
            )
        await cg.register_component(trigger, conf)
        await automation.build_automation(
            trigger,
            [
                (cg.std_vector.template(cg.uint8), "x"),
                (cg.uint32, "can_id"),
                (cg.bool_, "remote_transmission_request"),
            ],
            conf,
        )
