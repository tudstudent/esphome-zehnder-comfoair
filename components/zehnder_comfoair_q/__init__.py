import importlib.util
import sys
from pathlib import Path

from esphome import automation
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_TRIGGER_ID
from esphome.core import CORE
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

# Standard-library-only build-time selection compiler. Load it through importlib
# so the component works without relying on package-relative import side effects;
# the module validates only the shipped PDO fact projection.
_COMPILER_PATH = Path(__file__).resolve().parent / "selection_codegen.py"
_COMPILER_SPEC = importlib.util.spec_from_file_location(
    "zehnder_selection_codegen", _COMPILER_PATH
)
selection_compiler = importlib.util.module_from_spec(_COMPILER_SPEC)
sys.modules[_COMPILER_SPEC.name] = selection_compiler
_COMPILER_SPEC.loader.exec_module(selection_compiler)
compile_pdo_selections = selection_compiler.compile_pdo_selections
compile_pdo_requests = selection_compiler.compile_pdo_requests
PdoSelectionError = selection_compiler.PdoSelectionError


DEPENDENCIES = ["canbus"]

zehnder_comfoair_q_ns = cg.esphome_ns.namespace("zehnder_comfoair_q")
ZehnderComfoAirQ = zehnder_comfoair_q_ns.class_("ZehnderComfoAirQ", cg.Component)
# Raw receive automation on the component transport, not the physical canbus.
CanFrameTrigger = zehnder_comfoair_q_ns.class_(
    "CanFrameTrigger",
    automation.Trigger.template(cg.std_vector.template(cg.uint8), cg.uint32, cg.bool_),
    cg.Component,
)
# Typed post-commit serving trigger. Identities and time are by value; no sample
# pointer crosses this boundary.
PdoCommitTrigger = zehnder_comfoair_q_ns.class_(
    "PdoCommitTrigger",
    automation.Trigger.template(
        cg.uint16, cg.bool_, cg.uint8, cg.uint8, cg.uint8, cg.uint32, cg.uint64
    ),
)

# we don't use UPDATE_INTERVAL as it's only the requests we send, but updates can come in any time (if the value changes)
CONF_REQUEST_INTERVAL = "request_interval"
CONF_REQUEST_IDS = "request_ids"
CONF_REQUEST_DELAY = "request_delay"
CONF_REQUEST_LOCAL_NODE_ID = "local_node_id"

CONF_PDO_SELECTION = "pdo_selection"
CONF_ENDPOINT = "endpoint"
CONF_RECEIVE = "receive"
CONF_NODE = "node"
CONF_CACHE = "cache"
CONF_EXPOSE = "expose"
CONF_ON_PDO = "on_pdo"

# The compiler is the strict authority. This schema only gives ESPHome the
# already-validated entry keys; the raw config is compiled before any cv
# coercion so bool/int strictness cannot be bypassed.
PDO_SELECTION_ENTRY_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_ENDPOINT): cv.int_range(min=0, max=0x3FFF),
        cv.Required(CONF_RECEIVE): cv.one_of("none", "wildcard", "exact", lower=False),
        cv.Optional(CONF_NODE, default=0): cv.int_range(min=0, max=0x3F),
        cv.Optional(CONF_CACHE, default=False): cv.boolean,
        cv.Optional(CONF_EXPOSE, default=False): cv.boolean,
    }
)


def _validate_catalogue_inputs(config):
    entries = config.get(CONF_PDO_SELECTION, []) if isinstance(config, dict) else []
    try:
        compile_pdo_selections(entries)
    except PdoSelectionError as error:
        raise cv.Invalid(f"pdo_selection: {error}") from error
    request_ids = config.get(CONF_REQUEST_IDS, []) if isinstance(config, dict) else []
    # The empty default is not a configured value. Every explicit list or scalar
    # is validated as one complete ordered operation list before coercion, so a
    # numeric string or boolean cannot become an accepted integer behind it.
    if not (isinstance(request_ids, dict) and not request_ids):
        try:
            compile_pdo_requests(
                request_ids if isinstance(request_ids, (list, tuple))
                else [request_ids]
            )
        except PdoSelectionError as error:
            raise cv.Invalid(f"request_ids: {error}") from error
    return config


def _validate_compiled_request_ids(config):
    # The raw validator above cannot see values supplied as a scalar and wrapped
    # by ensure_list. Validate the final coerced ordered list as well so every
    # configuration shape gets the same catalogue/operation decision.
    try:
        compile_pdo_requests(config[CONF_REQUEST_IDS])
    except PdoSelectionError as error:
        raise cv.Invalid(f"request_ids: {error}") from error
    return config


CONFIG_SCHEMA = cv.All(
    _validate_catalogue_inputs,
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(ZehnderComfoAirQ),
            cv.GenerateID(CONF_CANBUS_ID): cv.use_id(CanbusComponent),
            cv.Optional(CONF_REQUEST_INTERVAL, default="1h"): cv.update_interval,
            cv.Optional(CONF_REQUEST_IDS, default={}): cv.ensure_list(
                cv.int_range(min=0, max=0x3fff),
            ),
            cv.Optional(CONF_REQUEST_DELAY, default="100ms"): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_REQUEST_LOCAL_NODE_ID, default=0x2a): cv.int_range(min=0x01, max=0x3f),
            cv.Optional(CONF_PDO_SELECTION, default=[]): cv.ensure_list(
                PDO_SELECTION_ENTRY_SCHEMA
            ),
            cv.Optional(CONF_ON_PDO): automation.validate_automation(
                {
                    cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(PdoCommitTrigger),
                }
            ),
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
    ),
    _validate_compiled_request_ids,
)


def _cpp_definition(definition):
    return cg.StructInitializer(
        cg.RawExpression("zehnder_comfoair_q::PdoDefinition"),
        ("endpoint_id", definition.endpoint_id),
        ("type", cg.RawExpression(f"zehnder_comfoair_q::PdoType::{definition.representation}")),
        ("registered_length", definition.registered_length),
        ("group_set", definition.group_set),
        ("passive_receive_allowed", definition.passive_receive_allowed),
        ("requires_comfocool", definition.condition != "NONE"),
    )


def _cpp_request_definition(definition):
    flags = 0
    if definition.registered:
        flags |= 1
    if definition.receive_role:
        flags |= 2
    if definition.operation_established:
        flags |= 4
    if definition.requires_comfocool:
        flags |= 8
    return cg.StructInitializer(
        cg.RawExpression("zehnder_comfoair_q::PdoRequestDefinition"),
        ("endpoint_id", definition.endpoint_id),
        ("group_set", definition.group_set),
        (
            "type",
            cg.RawExpression(
                f"zehnder_comfoair_q::PdoType::{definition.representation}"
            ),
        ),
        ("registered_length", definition.registered_length),
        ("flags", flags),
    )


def _cpp_selection(selection):
    scope = (
        "WILDCARD_NODE" if selection.receive == "wildcard" else "EXACT_NODE"
    )
    return cg.StructInitializer(
        cg.RawExpression("zehnder_comfoair_q::PdoSelection"),
        ("definition", _cpp_definition(selection.definition)),
        (
            "receive",
            cg.RawExpression(f"zehnder_comfoair_q::ReceiveScope::{scope}"),
        ),
        ("node", selection.node),
        ("cache", selection.cache),
        ("expose", selection.expose),
    )


async def to_code(config):
    # also set CAN bus parameters here (since they're fixed anyway)
    parent = await cg.get_variable(config[CONF_CANBUS_ID])
    cg.add(parent.set_use_extended_id(True))
    cg.add(parent.set_bitrate(CanSpeed.CAN_50KBPS))

    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_parent(parent))
    rmi_listener = int("zehnder_id" in CORE.config.get("zehnder_comfoair_rmi", {}))
    listener_count = len(config.get(CONF_ON_FRAME, [])) + 1 + rmi_listener
    cg.add(cg.RawStatement(f"if (!{var}->configure_frame_listeners({listener_count})) {var}->mark_failed();"))
    cg.add(var.set_update_interval(config[CONF_REQUEST_INTERVAL]))

    request_plan = compile_pdo_requests(config[CONF_REQUEST_IDS])
    request_definitions = ", ".join(
        str(_cpp_request_definition(definition))
        for definition in request_plan.definitions
    )
    cg.add_global(
        cg.RawStatement(
            "static const zehnder_comfoair_q::PdoRequestDefinition "
            "ZEHNDER_PDO_REQUEST_DEFINITIONS[] = {"
            + request_definitions
            + "};"
        )
    )
    cg.add(var.set_request_delay(config[CONF_REQUEST_DELAY]))
    cg.add(
        cg.RawStatement(
            f"if ({var}->set_local_node_id({config[CONF_REQUEST_LOCAL_NODE_ID]}) != "
            f"zehnder_comfoair_q::PdoRequestStatus::OK) "
            f'{{ ESP_LOGE("comfoairq", "PDO request local node configuration failed"); '
            f"{var}->mark_failed(); }}"
        )
    )
    cg.add(
        cg.RawStatement(
            f"if ({var}->set_request_definitions(ZEHNDER_PDO_REQUEST_DEFINITIONS, "
            f"sizeof(ZEHNDER_PDO_REQUEST_DEFINITIONS) / "
            f"sizeof(ZEHNDER_PDO_REQUEST_DEFINITIONS[0])) != "
            f"zehnder_comfoair_q::PdoRequestStatus::OK) "
            f'{{ ESP_LOGE("comfoairq", "PDO request definition configuration failed"); '
            f"{var}->mark_failed(); }}"
        )
    )
    request_ids = "{" + ", ".join(
        str(int(endpoint)) for endpoint in request_plan.request_ids
    ) + "}"
    cg.add(
        cg.RawStatement(
            f"if ({var}->set_request_ids(std::vector<uint16_t>{request_ids}) != "
            f"zehnder_comfoair_q::PdoRequestStatus::OK) "
            f'{{ ESP_LOGE("comfoairq", "PDO request list configuration failed"); '
            f"{var}->mark_failed(); }}"
        )
    )

    plan = compile_pdo_selections(config.get(CONF_PDO_SELECTION, []))
    cg.add_define("ZEHNDER_PDO_RX_CAPACITY", plan.rx_capacity)
    cg.add_define("ZEHNDER_PDO_CACHE_CAPACITY", plan.cache_capacity)
    on_pdo = config.get(CONF_ON_PDO, [])
    if on_pdo:
        cg.add_global(cg.RawStatement('#include "esphome/components/zehnder_comfoair_q/pdo_serving.h"'))
    cg.add_define("ZEHNDER_PDO_COMMIT_CALLBACK_CAPACITY", len(on_pdo))

    if plan.selections:
        vector = cg.RawExpression(
            "std::vector<zehnder_comfoair_q::PdoSelection>{"
            + ", ".join(str(_cpp_selection(selection)) for selection in plan.selections)
            + "}"
        )
        cg.add(
            cg.RawStatement(
                f'if (!{var}->set_pdo_selection({vector})) '
                f'{{ ESP_LOGE("comfoairq", "PDO selection configuration failed"); }}'
            )
        )

    for conf in on_pdo:
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID])
        cg.add(
            cg.RawStatement(
                f"if (!{var}->add_pdo_commit_callback("
                f"zehnder_comfoair_q::PdoCommitTrigger::callback, {trigger})) "
                f'{{ ESP_LOGE("comfoairq", "PDO commit callback registration failed"); }}'
            )
        )
        await automation.build_automation(
            trigger,
            [
                (cg.uint16, "endpoint"),
                (cg.bool_, "selection_any_node"),
                (cg.uint8, "selection_node"),
                (cg.uint8, "sample_node"),
                (cg.uint8, "sample_group"),
                (cg.uint32, "received_ms"),
                (cg.uint64, "commit_id"),
            ],
            conf,
        )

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
