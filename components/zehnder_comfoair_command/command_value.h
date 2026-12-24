#pragma once
#include "../zehnder_comfoair_rmi/rmi_consumer.h"
#include <cmath>

namespace zehnder_comfoair_q {
enum class CommandPermission : uint8_t { CONTROL, FILTER_REQUEST_ONLY, TIMER_SERVER_CHECK, EXPLICIT_CONTROLLER_MUTATION };
enum class CommandTargetKind : uint8_t { PROPERTY, TIMER, PROGRAM, CONTROLLER_ACTION };
enum class ProgramKind : uint8_t { AUTO, BALANCE };
struct CommandTarget {
    CommandTargetKind kind = CommandTargetKind::PROPERTY;
    uint8_t peer = 0, unit = 0, subunit = 0, entry = 0;
    static CommandTarget property(ReadSource value) { return {CommandTargetKind::PROPERTY,value.peer,value.unit,value.subunit,value.property}; }
    static CommandTarget timer(TimerTarget value) { return {CommandTargetKind::TIMER,value.peer,21,value.subunit,value.index}; }
    static CommandTarget program(ProgramKind value) { return {CommandTargetKind::PROGRAM,0,0,0,uint8_t(value)}; }
    static CommandTarget controller_action(ControllerActionTarget value) { return {CommandTargetKind::CONTROLLER_ACTION,value.peer,controller_action_unit(value.action),1,controller_action_opcode(value.action)}; }
    bool operator==(const CommandTarget &other) const {
        return kind==other.kind && peer==other.peer && unit==other.unit && subunit==other.subunit && entry==other.entry;
    }
};
enum class CommandAdmission : uint8_t { ALLOW, ALLOW_SERVER_CHECK_REQUIRED };
enum class ServerObligation : uint8_t { NONE, MODULE_READY, CONTROLLER_ACTION_CONDITION };
struct CommandSelection {
    const char *key = nullptr;
    CommandTarget target{};
    Representation representation = Representation::UNKNOWN;
    int64_t minimum = 0, maximum = 0;
    CommandPermission permission = CommandPermission::CONTROL;
    bool ui_consumer = false;
};
struct CommandValue {
    Representation representation = Representation::UNKNOWN;
    WireValue numeric{};
    static CommandValue u8(uint8_t value) { return {Representation::UINT8, {value, false}}; }
    static CommandValue u16(uint16_t value) { return {Representation::UINT16, {value, false}}; }
};
enum class CommandOrigin : uint8_t { USER_ACTION, APPLICATION_ACTION };
struct ExplicitCommandIntent {
    CommandOrigin origin;
    static ExplicitCommandIntent user_action() { return {CommandOrigin::USER_ACTION}; }
    static ExplicitCommandIntent application_action() { return {CommandOrigin::APPLICATION_ACTION}; }
};
struct ExplicitControllerMutationIntent {
    ExplicitCommandIntent command;
    bool unknown_effects_acknowledged = false;
    static ExplicitControllerMutationIntent acknowledge_unknown_effects(ExplicitCommandIntent command) { return {command,true}; }
};
enum class CommandSubmitStatus : uint8_t { ACCEPTED, NO_SELECTION, INVALID_ARGUMENT, NOT_READY, BUSY, NO_CAPACITY, STOPPED, TRANSPORT_ERROR, NO_CHANGE };
struct CommandSubmitResult {
    CommandSubmitStatus status = CommandSubmitStatus::NOT_READY;
    uint32_t handle = 0;
    bool accepted() const { return status == CommandSubmitStatus::ACCEPTED; }
};
enum class CommandPhase : uint8_t { NONE, PENDING, ACKNOWLEDGED, SERVER_ERROR, PROTOCOL_ERROR, TIMEOUT, CANCELLED, TRANSPORT_ERROR };
// Classification consumes typed executor metadata, not CAN flags or numeric codes.
inline CommandPhase command_phase_for_outcome(const RmiOutcome &outcome) {
    switch (outcome.status) {
        case RmiOutcomeStatus::OK: return CommandPhase::ACKNOWLEDGED;
        case RmiOutcomeStatus::ERROR:
            return outcome.origin == RmiOutcomeOrigin::REMOTE ? CommandPhase::SERVER_ERROR : CommandPhase::PROTOCOL_ERROR;
        case RmiOutcomeStatus::TIMEOUT: return CommandPhase::TIMEOUT;
        case RmiOutcomeStatus::CANCELLED: return CommandPhase::CANCELLED;
        case RmiOutcomeStatus::TRANSPORT_ERROR: return CommandPhase::TRANSPORT_ERROR;
    }
    return CommandPhase::NONE;
}
struct CommandSnapshot {
    CommandTarget target{};
    CommandValue requested{};
    CommandOrigin origin = CommandOrigin::USER_ACTION;
    uint32_t handle = 0, submitted_ms = 0;
    CommandPhase phase = CommandPhase::NONE;
    RmiOutcome outcome{};
    TimerArguments timer{};
    CommandAdmission admission = CommandAdmission::ALLOW;
    ServerObligation obligation = ServerObligation::NONE;
    ActionServerCondition action_condition = ActionServerCondition::NONE;
    bool operation_pre_mutation_rejected = false;
    bool present = false, pending = false, attempted = false;
    // ACK and every post-send failure leave device application/persistence unconfirmed.
};
inline bool command_value_valid(const CommandSelection &selection, const CommandValue &value) {
    if (selection.target.kind != CommandTargetKind::PROPERTY || selection.representation != value.representation ||
        !representation_value_fits(value.representation, value.numeric)) return false;
    if (selection.permission == CommandPermission::FILTER_REQUEST_ONLY &&
        !(selection.target.unit == 28 && selection.target.subunit == 1 && selection.target.entry == 3 &&
          value.representation == Representation::UINT16)) return false;
    if (value.numeric.is_signed) {
        const auto numeric = value.numeric.signed_value();
        return numeric >= selection.minimum && numeric <= selection.maximum;
    }
    return selection.minimum >= 0 && value.numeric.raw >= uint64_t(selection.minimum) && value.numeric.raw <= uint64_t(selection.maximum);
}
inline bool timer_pre_mutation_rejected(const CommandSnapshot &snapshot) {
    return snapshot.target.kind == CommandTargetKind::TIMER && snapshot.target.unit == 21 &&
        snapshot.admission == CommandAdmission::ALLOW_SERVER_CHECK_REQUIRED && snapshot.outcome.kind == RmiRequestKind::ACTION &&
        snapshot.outcome.status == RmiOutcomeStatus::ERROR && snapshot.outcome.origin == RmiOutcomeOrigin::REMOTE &&
        snapshot.outcome.error_code == 0x11;
}
struct ProgramDefinition {
    const char *key = nullptr;
    ProgramKind kind = ProgramKind::AUTO;
    uint16_t first = 0;
    uint8_t count = 0;
    uint16_t a = 0, b = 0, c = 0;
};
enum class ProgramChildState : uint8_t { RESERVED, PENDING, TERMINAL, SKIPPED, NOT_ATTEMPTED };
struct ProgramChildResult { ProgramChildState state = ProgramChildState::RESERVED; CommandSnapshot command{}; };
struct ProgramSnapshot {
    CommandTarget target{};
    uint32_t handle = 0;
    CommandOrigin origin = CommandOrigin::USER_ACTION;
    uint8_t count = 0;
    std::array<ProgramChildResult,5> children{}; // Bounded caller-owned copy; runtime has only selected child slots.
    CommandSubmitStatus failure = CommandSubmitStatus::ACCEPTED;
    bool dispatch_closed = false, complete = false, partial = false;
};
inline bool command_ui_value(Representation representation, float input, CommandValue &out) {
    if (!std::isfinite(input) || input < 0 || std::floor(input) != input) return false;
    if (representation == Representation::UINT8 && input <= 255) { out = CommandValue::u8(uint8_t(input)); return true; }
    if (representation == Representation::UINT16 && input <= 65535) { out = CommandValue::u16(uint16_t(input)); return true; }
    return false;
}
}
