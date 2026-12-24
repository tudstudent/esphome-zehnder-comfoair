#include "components/zehnder_comfoair_command/command_value.h"
#include <cassert>
#include <cstdio>
int main() {
    using namespace zehnder_comfoair_q;
    uint8_t bytes[3]{}; std::size_t written=0;
    assert(encode_rmi_controller_action({1,ControllerAction::POWER_REQUEST},bytes,3,written)==RmiCodecStatus::OK);
    assert(written==3 && bytes[0]==0x80 && bytes[1]==0x18 && bytes[2]==1);
    assert(encode_rmi_controller_action({63,ControllerAction::PERIPHERAL_REQUEST},bytes,3,written)==RmiCodecStatus::OK);
    assert(written==3 && bytes[0]==0x80 && bytes[1]==0x24 && bytes[2]==1);
    struct Expected { ControllerAction action; uint8_t opcode,unit; ActionServerCondition condition; };
    const Expected expected[]={
        {ControllerAction::RF_REQUEST,0x80,0x1b,ActionServerCondition::RF_ACTIVE},
        {ControllerAction::RF_TRANSITION,0x81,0x1b,ActionServerCondition::RF_ACTIVE},
        {ControllerAction::FILTER_MODE1_ACTION,0x80,0x1c,ActionServerCondition::FILTER_MODE1},
        {ControllerAction::FILTER_MODE2_ACTION1,0x81,0x1c,ActionServerCondition::FILTER_MODE2},
        {ControllerAction::FILTER_MODE2_ACTION0,0x82,0x1c,ActionServerCondition::FILTER_MODE2},
        {ControllerAction::FILTER_REQUEST,0x83,0x1c,ActionServerCondition::NONE},
        {ControllerAction::TELEMETRY_ACTION,0x81,0x2a,ActionServerCondition::TELEMETRY_MODE_ACTION_AND_TRANSITION}};
    for (const auto &row:expected) {
        assert(encode_rmi_controller_action({2,row.action},bytes,3,written)==RmiCodecStatus::OK);
        assert(written==3 && bytes[0]==row.opcode && bytes[1]==row.unit && bytes[2]==1);
        assert(controller_action_condition(row.action)==row.condition);
        assert(controller_action_identity(row.unit,row.opcode)==row.action);
        assert(!controller_action_valid(controller_action_identity(row.unit,0x7f)));
    }
    assert(!controller_action_valid(static_cast<ControllerAction>(0x1b)));
    assert(encode_rmi_controller_action({0,ControllerAction::POWER_REQUEST},bytes,3,written)==RmiCodecStatus::INVALID && written==0);
    assert(encode_rmi_controller_action({1,ControllerAction::POWER_REQUEST},bytes,2,written)==RmiCodecStatus::TOO_LARGE && written==0);
    const auto flag=CommandTarget::controller_action({1,ControllerAction::POWER_REQUEST});
    assert(!(flag==CommandTarget::property({1,24,1,128})));
    CommandSelection selection; selection.target=flag;
    assert(!command_value_valid(selection,CommandValue::u8(1)));
    CommandSnapshot outcome; outcome.target=flag; outcome.outcome.error_code=0x11;
    outcome.outcome.status=RmiOutcomeStatus::ERROR; outcome.outcome.origin=RmiOutcomeOrigin::REMOTE;
    assert(!timer_pre_mutation_rejected(outcome));
    assert(!ExplicitControllerMutationIntent{ExplicitCommandIntent::user_action()}.unknown_effects_acknowledged);
    std::puts("PASS: nine named vectors, exact per-operation server conditions and internal typed boundaries; no engine rejection feeds");
}
