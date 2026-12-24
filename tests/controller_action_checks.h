#pragma once
#include "esphome/components/zehnder_comfoair_command/zehnder_comfoair_command.h"
#include "esphome/components/zehnder_comfoair_read/zehnder_comfoair_read.h"
#include "esphome/components/test_canbus/test_canbus.h"

namespace controller_action_test {
inline void run(zehnder_comfoair_q::ZehnderComfoAirCommand &client,
                esphome::test_canbus::TestCanbus &bus) {
    using namespace zehnder_comfoair_q;
    using esphome::test_canbus::check;
    const auto intent = ExplicitControllerMutationIntent::acknowledge_unknown_effects(ExplicitCommandIntent::user_action());
    check(!client.is_failed() && bus.sent.empty(), "selected flag actions create no boot traffic");
    check(client.submit_controller_action("power", {ExplicitCommandIntent::user_action(),false}).status == CommandSubmitStatus::INVALID_ARGUMENT && bus.sent.empty(),
          "selection and ordinary command intent do not acknowledge unknown effects");
    check(client.submit_controller_action("absent", intent).status == CommandSubmitStatus::NO_SELECTION && bus.sent.empty(), "unselected action does not transmit");
    auto power = client.submit_controller_action("power", intent);
    auto peripheral = client.submit_controller_action("peripheral", intent);
    check(power.accepted() && peripheral.accepted() && bus.sent.size() == 2, "two selected actions use shared command resources");
    if (bus.sent.size() != 2) return;
    const uint8_t power_bytes[]={0x80,0x18,0x01}, peripheral_bytes[]={0x80,0x24,0x01};
    check(bus.sent[0].can_data_length_code==3 && bus.sent[1].can_data_length_code==3 &&
          std::memcmp(bus.sent[0].data,power_bytes,3)==0 && std::memcmp(bus.sent[1].data,peripheral_bytes,3)==0,
          "independent exact expected no-argument request vectors");
    CommandSnapshot snapshot;
    check(client.copy_requested("power",snapshot) && snapshot.pending && snapshot.attempted && snapshot.target == CommandTarget::controller_action({1,ControllerAction::POWER_REQUEST}),
          "pending intent retains exact tagged operation and destination identity");
    check(client.submit_controller_action("power",intent).status == CommandSubmitStatus::BUSY && bus.sent.size() == 2, "in-flight same operation is not silently queued");
    bus.receive_frame(make_rmi_response_expectation(bus.sent[0].can_id),{});
    bus.receive_frame(make_rmi_response_expectation(bus.sent[1].can_id),{});
    check(client.copy_outcome(power.handle,snapshot) && snapshot.phase == CommandPhase::ACKNOWLEDGED &&
          snapshot.outcome.origin == RmiOutcomeOrigin::REMOTE && snapshot.outcome.kind == RmiRequestKind::ACTION &&
          !snapshot.pending && snapshot.attempted && !snapshot.operation_pre_mutation_rejected,
          "empty ACK is a retained request outcome, not reported state or no-mutation proof");
    check(client.submit_controller_action("power",intent).status == CommandSubmitStatus::NO_CAPACITY && bus.sent.size() == 2, "unconsumed terminal outcomes exert backpressure");
    check(client.consume_outcome(power.handle,snapshot) && client.consume_outcome(peripheral.handle,snapshot) &&
          snapshot.target == CommandTarget::controller_action({2,ControllerAction::PERIPHERAL_REQUEST}), "independent outcome credits and destination identities survive consumption");
    auto cancelled = client.submit_controller_action("power",intent);
    check(cancelled.accepted() && client.cancel(cancelled.handle), "ordinary public cancellation of an attempted action");
    check(client.consume_outcome(cancelled.handle,snapshot) && snapshot.phase == CommandPhase::CANCELLED && snapshot.attempted && !snapshot.operation_pre_mutation_rejected,
          "cancellation does not imply the attempted mutation was prevented");
    auto timeout = client.submit_controller_action("peripheral",intent);
    check(timeout.accepted(), "ordinary explicit no-reply request admitted");
    esphome::delay(1100);
    client.loop();
    check(client.consume_outcome(timeout.handle,snapshot) && snapshot.phase == CommandPhase::TIMEOUT && snapshot.attempted,
          "normal no-reply deadline is bounded and retains attempted state");
    check(bus.sent.size() == 4, "no automatic retry, compensation, or telemetry-driven action");
}
inline void extended(zehnder_comfoair_q::ZehnderComfoAirCommand &client,
                     esphome::test_canbus::TestCanbus &bus) {
    using namespace zehnder_comfoair_q;
    using esphome::test_canbus::check;
    struct Expected { const char *key; uint8_t peer,unit,opcode; ActionServerCondition condition; };
    const Expected operations[]={
        {"rf_request",3,0x1b,0x80,ActionServerCondition::RF_ACTIVE},
        {"rf_transition",4,0x1b,0x81,ActionServerCondition::RF_ACTIVE},
        {"filter_mode1_action",5,0x1c,0x80,ActionServerCondition::FILTER_MODE1},
        {"filter_mode2_action1",6,0x1c,0x81,ActionServerCondition::FILTER_MODE2},
        {"filter_mode2_action0",7,0x1c,0x82,ActionServerCondition::FILTER_MODE2},
        {"filter_request",8,0x1c,0x83,ActionServerCondition::NONE},
        {"telemetry_action",9,0x2a,0x81,ActionServerCondition::TELEMETRY_MODE_ACTION_AND_TRANSITION}};
    const auto intent=ExplicitControllerMutationIntent::acknowledge_unknown_effects(ExplicitCommandIntent::application_action());
    for (const auto &operation:operations) {
        const auto first=bus.sent.size();
        check(client.submit_controller_action(operation.key,{ExplicitCommandIntent::application_action(),false}).status==CommandSubmitStatus::INVALID_ARGUMENT && bus.sent.size()==first,
              "each action requires per-call informed intent, not selection or host readiness");
        const auto result=client.submit_controller_action(operation.key,intent);
        check(result.accepted() && bus.sent.size()==first+1,"named action uses existing shared executor without readiness probes");
        if (!result.accepted() || bus.sent.size()!=first+1) return;
        const auto &frame=bus.sent.back();
        check(frame.can_data_length_code==3 && frame.data[0]==operation.opcode && frame.data[1]==operation.unit && frame.data[2]==1,
              "each independent literal request vector has no argument byte");
        CommandSnapshot snapshot;
        check(client.copy_requested(operation.key,snapshot) && snapshot.target.peer==operation.peer && snapshot.target.unit==operation.unit &&
              snapshot.target.entry==operation.opcode && snapshot.target.kind==CommandTargetKind::CONTROLLER_ACTION && snapshot.action_condition==operation.condition &&
              snapshot.admission==(operation.condition==ActionServerCondition::NONE?CommandAdmission::ALLOW:CommandAdmission::ALLOW_SERVER_CHECK_REQUIRED) &&
              snapshot.obligation==(operation.condition==ActionServerCondition::NONE?ServerObligation::NONE:ServerObligation::CONTROLLER_ACTION_CONDITION),
              "exact identity and actual server condition remain typed pending metadata, not host-satisfied");
        bus.receive_frame(make_rmi_response_expectation(frame.can_id),{});
        check(client.consume_outcome(result.handle,snapshot) && snapshot.phase==CommandPhase::ACKNOWLEDGED && snapshot.origin==CommandOrigin::APPLICATION_ACTION &&
              snapshot.action_condition==operation.condition && snapshot.attempted && !snapshot.operation_pre_mutation_rejected,
              "empty ACK is a request outcome with condition retained, never physical completion");
        if (operation.condition!=ActionServerCondition::NONE) {
            const auto rejected=client.submit_controller_action(operation.key,intent);
            check(rejected.accepted(),"normal server-enforced-condition attempt is locally admitted without invented host provider");
            bus.receive_frame(make_rmi_response_expectation(bus.sent.back().can_id)|(1u<<15),{0x1f});
            check(client.consume_outcome(rejected.handle,snapshot) && snapshot.phase==CommandPhase::SERVER_ERROR && snapshot.outcome.origin==RmiOutcomeOrigin::REMOTE &&
                  snapshot.outcome.error_code==0x1f && snapshot.action_condition==operation.condition && snapshot.attempted && !snapshot.operation_pre_mutation_rejected,
                  "ordinary remote condition error is not proof of no mutation or a physical-state sample");
        }
    }
    auto cancelled=client.submit_controller_action("rf_request",intent);
    check(cancelled.accepted() && client.cancel(cancelled.handle),"RF action uses standard local cancel without sending RF transition or undo");
    CommandSnapshot snapshot;
    check(client.consume_outcome(cancelled.handle,snapshot) && snapshot.phase==CommandPhase::CANCELLED && snapshot.action_condition==ActionServerCondition::RF_ACTIVE && snapshot.attempted,
          "RF cancellation retains server condition and unknown post-attempt effect");
    auto timeout=client.submit_controller_action("telemetry_action",intent);
    const auto sent=bus.sent.size();
    check(timeout.accepted(),"telemetry action ordinary no-reply request admitted");
    esphome::delay(1100);client.loop();
    check(client.consume_outcome(timeout.handle,snapshot) && snapshot.phase==CommandPhase::TIMEOUT && snapshot.action_condition==ActionServerCondition::TELEMETRY_MODE_ACTION_AND_TRANSITION &&
          snapshot.attempted && bus.sent.size()==sent,"telemetry deadline retains unknown effect with no retry or state invention");
}
inline void composed(zehnder_comfoair_q::ZehnderComfoAirCommand &client,
                     zehnder_comfoair_q::ZehnderComfoAirRead &reader,
                     esphome::test_canbus::TestCanbus &bus) {
    using namespace zehnder_comfoair_q;
    using esphome::test_canbus::check;
    const ReadSource source{1,28,1,3};
    check(reader.request(source,RmiGetType::ACTUAL), "existing selected read shares owner with new commands");
    const auto response=make_rmi_response_expectation(bus.sent.back().can_id);
    bus.receive_frame(response,{0x34,0x12});
    ZehnderComfoAirRead::Sample before,after;
    check(reader.copy_reported(source,before) && before.value.raw==0x1234 && before.length==2 && before.encoded[0]==0x34 && before.encoded[1]==0x12,
          "read result retains exact typed bytes and value");
    auto set=client.submit("filter",CommandValue::u16(180),ExplicitCommandIntent::user_action());
    const auto set_response=make_rmi_response_expectation(bus.sent.back().can_id);
    auto timer=client.submit_timer("fan",TimerArguments::disable(),ExplicitCommandIntent::user_action());
    const auto timer_response=make_rmi_response_expectation(bus.sent.back().can_id);
    check(set.accepted() && timer.accepted(), "existing SET and timer commands use same selected command client");
    bus.receive_frame(set_response,{});bus.receive_frame(timer_response,{});
    CommandSnapshot result;
    check(client.consume_outcome(set.handle,result) && result.phase==CommandPhase::ACKNOWLEDGED && result.requested.numeric.raw==180,
          "numeric SET retains its exact requested value and acknowledgement");
    check(client.consume_outcome(timer.handle,result) && result.phase==CommandPhase::ACKNOWLEDGED && result.obligation==ServerObligation::MODULE_READY,
          "timer retains existing explicit server obligation");
    check(reader.copy_reported(source,after) && after.commit_id==before.commit_id && after.value.raw==before.value.raw && after.can_id==response,
          "commands never overwrite independently reported source values");
}
}
