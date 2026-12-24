#pragma once
#include "rmi_read.h"

namespace zehnder_comfoair_q {
// Exhaustive named no-argument contracts, not an arbitrary opcode API.
enum class ControllerAction : uint16_t {
    POWER_REQUEST = 0x1880, PERIPHERAL_REQUEST = 0x2480,
    RF_REQUEST = 0x1b80, RF_TRANSITION = 0x1b81,
    FILTER_MODE1_ACTION = 0x1c80, FILTER_MODE2_ACTION1 = 0x1c81,
    FILTER_MODE2_ACTION0 = 0x1c82, FILTER_REQUEST = 0x1c83,
    TELEMETRY_ACTION = 0x2a81,
};
enum class ActionServerCondition : uint8_t {
    NONE, RF_ACTIVE, FILTER_MODE1, FILTER_MODE2, TELEMETRY_MODE_ACTION_AND_TRANSITION,
};
struct ControllerActionTarget {
    uint8_t peer = 0;
    ControllerAction action = ControllerAction::POWER_REQUEST;
};
inline bool controller_action_valid(ControllerAction action) {
    switch (action) {
        case ControllerAction::POWER_REQUEST: case ControllerAction::PERIPHERAL_REQUEST:
        case ControllerAction::RF_REQUEST: case ControllerAction::RF_TRANSITION:
        case ControllerAction::FILTER_MODE1_ACTION: case ControllerAction::FILTER_MODE2_ACTION1:
        case ControllerAction::FILTER_MODE2_ACTION0: case ControllerAction::FILTER_REQUEST:
        case ControllerAction::TELEMETRY_ACTION: return true;
    }
    return false;
}
inline uint8_t controller_action_unit(ControllerAction action) { return uint16_t(action) >> 8; }
inline uint8_t controller_action_opcode(ControllerAction action) { return uint16_t(action) & 0xff; }
inline ActionServerCondition controller_action_condition(ControllerAction action) {
    switch (action) {
        case ControllerAction::RF_REQUEST: case ControllerAction::RF_TRANSITION: return ActionServerCondition::RF_ACTIVE;
        case ControllerAction::FILTER_MODE1_ACTION: return ActionServerCondition::FILTER_MODE1;
        case ControllerAction::FILTER_MODE2_ACTION1: case ControllerAction::FILTER_MODE2_ACTION0: return ActionServerCondition::FILTER_MODE2;
        case ControllerAction::TELEMETRY_ACTION: return ActionServerCondition::TELEMETRY_MODE_ACTION_AND_TRANSITION;
        default: return ActionServerCondition::NONE;
    }
}
inline ControllerAction controller_action_identity(uint8_t unit, uint8_t opcode) {
    return static_cast<ControllerAction>((uint16_t(unit) << 8) | opcode);
}
inline RmiCodecStatus encode_rmi_controller_action(const ControllerActionTarget &target, uint8_t *out,
                                                  std::size_t capacity, std::size_t &written) {
    written = 0;
    if (!controller_action_valid(target.action) || target.peer < 1 || target.peer > 63 || !out)
        return RmiCodecStatus::INVALID;
    if (capacity < 3) return RmiCodecStatus::TOO_LARGE;
    out[0] = controller_action_opcode(target.action); out[1] = controller_action_unit(target.action); out[2] = 1;
    written = 3;
    return RmiCodecStatus::OK;
}
}
