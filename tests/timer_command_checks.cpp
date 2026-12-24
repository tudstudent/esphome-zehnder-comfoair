#include "components/zehnder_comfoair_command/command_value.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace zehnder_comfoair_q;
    for (uint8_t sub=1;sub<=10;++sub) {
        const uint8_t expected_index=sub==1?11:sub==9?2:1;
        assert(TIMER_INDEX_MAX[sub-1]==expected_index);
        assert(!timer_target_valid({1,sub,0}) && !timer_target_valid({1,sub,uint8_t(expected_index+1)}) && !timer_target_valid({1,sub,255}));
        for (uint8_t index=1;index<=expected_index;++index) {
            TimerTarget target{1,sub,index};
            uint8_t bytes[13]{};std::size_t written=0;
            assert(encode_rmi_timer(target,TimerArguments::disable(),bytes,sizeof(bytes),written)==RmiCodecStatus::OK && written==4 && bytes[0]==133 && bytes[1]==21 && bytes[2]==sub && bytes[3]==index);
            for (uint8_t value=0;value<=TIMER_VALUE_MAX[sub-1];++value) {
                for (uint32_t duration:{1u,900u,3600u,10800u,43200u,0xffffffffu}) {
                    assert(encode_rmi_timer(target,TimerArguments::enable(value,duration),bytes,sizeof(bytes),written)==RmiCodecStatus::OK);
                    assert(written==13 && bytes[0]==132 && bytes[2]==sub && bytes[3]==index && bytes[4]==0 && bytes[12]==value);
                    for(unsigned i=0;i<4;++i) assert(bytes[8+i]==uint8_t(duration>>(8*i)));
                }
            }
            assert(!timer_arguments_valid(target,TimerArguments::enable(uint8_t(TIMER_VALUE_MAX[sub-1]+1))));
        }
    }
    const auto timer=CommandTarget::timer({1,1,1});
    const auto property=CommandTarget::property({1,21,1,1});
    const auto program=CommandTarget::program(ProgramKind::AUTO);
    assert(!(timer==property) && !(timer==program) && !(program==property));
    CommandSnapshot result;result.target=timer;result.admission=CommandAdmission::ALLOW_SERVER_CHECK_REQUIRED;
    result.obligation=ServerObligation::MODULE_READY;result.outcome.kind=RmiRequestKind::ACTION;
    result.outcome.status=RmiOutcomeStatus::ERROR;result.outcome.origin=RmiOutcomeOrigin::REMOTE;result.outcome.error_code=0x11;
    assert(timer_pre_mutation_rejected(result));
    result.outcome.origin=RmiOutcomeOrigin::LOCAL;assert(!timer_pre_mutation_rejected(result));
    result.outcome.origin=RmiOutcomeOrigin::REMOTE;result.target=property;assert(!timer_pre_mutation_rejected(result));
    result.target=program;assert(!timer_pre_mutation_rejected(result));
    result.target=timer;result.outcome.error_code=0x1e;assert(!timer_pre_mutation_rejected(result));
    std::puts("PASS: declared WIRE index/value domains, current durations/sentinels, exact timer/property/program tags and operation-only REMOTE0x11 qualification");
    std::printf("NATIVE_LAYOUT snapshot=%zu caller_program_copy=%zu outcome=%zu (not target ABI proof)\n",sizeof(CommandSnapshot),sizeof(ProgramSnapshot),sizeof(RmiOutcome));
}
