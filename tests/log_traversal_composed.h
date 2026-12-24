#pragma once
#include "log_traversal_checks.h"
#include "esphome/components/zehnder_comfoair_command/zehnder_comfoair_command.h"
namespace log_traversal_test {
inline void composed(ZehnderComfoAirRead &reader,ZehnderComfoAirCommand &commands,esphome::test_canbus::TestCanbus &bus) {
    ZehnderComfoAirRead::Log before,after;
    check(reader.copy_log(record,before),"mixed consumer begins with exact prior LOG source");
    const ReadSource filter{1,28,1,3};
    check(reader.request(filter,RmiGetType::ACTUAL),"ordinary setting GET coexists with selected mutating LOG retrieval");
    reply(bus,make_rmi_response_expectation(bus.sent.back().can_id),{0x34,0x12});
    ZehnderComfoAirRead::Sample source;
    check(reader.copy_reported(filter,source) && source.value.raw==0x1234 && source.encoded[0]==0x34 && source.encoded[1]==0x12,"exact property source remains distinct from LOG fields");
    const auto action=commands.submit_controller_action("rf",ExplicitControllerMutationIntent::acknowledge_unknown_effects(ExplicitCommandIntent::user_action()));
    check(action.accepted(),"R2 controller action uses the same execution owner alongside LOG");
    reply(bus,make_rmi_response_expectation(bus.sent.back().can_id),{});
    CommandSnapshot command;
    check(commands.consume_outcome(action.handle,command) && command.phase==CommandPhase::ACKNOWLEDGED && command.action_condition==ActionServerCondition::RF_ACTIVE,"RF condition/outcome not relabelled as LOG data or readiness");
    check(reader.request_error_bitmap({4}),"bitmap selected operation shares owner with LOG");
    std::vector<uint8_t> bitmap(32);for (unsigned i=0;i<32;++i) bitmap[i]=uint8_t(i);
    reply(bus,make_rmi_response_expectation(bus.sent.back().can_id),bitmap);
    ZehnderComfoAirRead::Bitmap bits;
    check(reader.copy_error_bitmap({4},bits) && bits.words[0].raw==0x0706050403020100ULL,"canonical bitmap raw store remains exact and disjoint");
    const TimerTarget timer{5,9,2};
    check(reader.request_timer_evaluation(timer,TimerEvaluationIntent::ACKNOWLEDGE_POSSIBLE_DELETE_AND_DIRTY),"existing explicit timer83 consent remains required and usable");
    reply(bus,make_rmi_response_expectation(bus.sent.back().can_id),std::vector<uint8_t>(14,0));
    ZehnderComfoAirRead::TimerEvaluation evaluation;
    check(reader.copy_timer_evaluation(timer,evaluation) && evaluation.length==14 && evaluation.present,"timer canonical result survives new LOG partition");
    const ReadSource version{6,2,1,5};
    check(reader.request(version,RmiGetType::ACTUAL),"VERSION selected read remains usable");
    reply(bus,make_rmi_response_expectation(bus.sent.back().can_id),{1,2,3,4});
    check(reader.copy_reported(version,source) && source.representation==Representation::VERSION && source.value.raw==0x04030201,"VERSION remains exact raw uint32, no semantic conversion");
    check(reader.request(8),"real existing two-TEXT grouped selection remains usable");
    reply(bus,make_rmi_response_expectation(bus.sent.back().can_id),{'N',0,'T',0});
    check(reader.copy_reported(ReadSource{7,1,1,20},source) && source.length==2 && source.encoded[0]=='N',"NODE member keeps exact grouped identity/text");
    check(reader.copy_reported(ReadSource{7,26,1,4},source) && source.length==2 && source.encoded[0]=='T',"second grouped member keeps independent identity/text");
    check(reader.copy_log(record,after) && before.commit_id==after.commit_id && before.length==after.length && before.encoded==after.encoded,
          "other selected execution/results never overwrite LOG reported bytes or create feedback writes");
}
}
