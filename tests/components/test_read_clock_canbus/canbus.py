from __future__ import annotations

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import canbus
from esphome.const import CONF_ID
from esphome.core import ID
from esphome.types import ConfigType

TestReadClockCanbus = cg.esphome_ns.namespace("test_read_clock_canbus").class_("TestReadClockCanbus", canbus.CanbusComponent)
CONFIG_SCHEMA = canbus.CANBUS_SCHEMA.extend({cv.GenerateID(): cv.declare_id(TestReadClockCanbus)})


async def to_code(config: ConfigType) -> None:
    """Register the host-only fault/delay fake CAN bus for a host test.

    ``config`` is the validated ESPHome canbus platform configuration; its
    ``CONF_ID`` must already be a declared ``ID`` or ``TypeError`` is raised.
    The fixture registers through the standard canbus component so host tests
    can inject counted send failures, a synchronous send delay, and inspect
    attempted/sent frames without production hooks or clock injection.
    """
    clock_id = config[CONF_ID]
    if not isinstance(clock_id, ID):
        raise TypeError("test_read_clock_canbus requires a declared ID")
    var = cg.new_Pvariable(clock_id)
    await canbus.register_canbus(var, config)
