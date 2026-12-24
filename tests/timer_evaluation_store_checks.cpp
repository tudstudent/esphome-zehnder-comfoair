#include "components/zehnder_comfoair_read/reported_store.h"
#include <cassert>
#include <cstdio>
using namespace zehnder_comfoair_q;
int main() {
    assert(!timer_evaluation_intent_valid(TimerEvaluationIntent::NOT_AUTHORIZED));
    assert(!timer_evaluation_intent_valid(static_cast<TimerEvaluationIntent>(2)));
    assert(timer_evaluation_intent_valid(TimerEvaluationIntent::ACKNOWLEDGE_POSSIBLE_DELETE_AND_DIRTY));
    for (uint8_t sub = 1; sub <= 10; ++sub) {
        assert(timer_target_valid({1, sub, TIMER_INDEX_MAX[sub-1]}));
        assert(!timer_target_valid({1, sub, uint8_t(TIMER_INDEX_MAX[sub-1]+1)}));
        assert(!timer_target_valid({1, sub, 0}));
        assert(!timer_target_valid({1, sub, 255}));
    }
    assert(!timer_target_valid({0,1,1}) && !timer_target_valid({64,1,1}));
    assert(!timer_target_valid({1,0,1}) && !timer_target_valid({1,11,1}));
    uint8_t encoded[4]{}; std::size_t written = 0;
    const TimerTarget target{1,9,2};
    assert(encode_rmi_timer_evaluation(target, encoded, 4, written) == RmiCodecStatus::OK);
    assert(written==4 && encoded[0]==0x83 && encoded[1]==0x15 && encoded[2]==9 && encoded[3]==2);
    const uint8_t bytes[14]={0xA5,1,0x23,0x45,0x67,0x89,0xAB,0xCD,0xEF,0xFF,0xFF,0xFF,0xFF,0x7E};
    RmiTimerEvaluationReply decoded;
    assert(decode_rmi_timer_evaluation_reply(bytes,14,decoded)==RmiCodecStatus::OK);
    assert(decoded.raw_byte==0xA5 && decoded.value_byte==0x7E && decoded.raw_words[0]==0x67452301 &&
           decoded.raw_words[1]==0xEFCDAB89 && decoded.raw_words[2]==UINT32_MAX);
    for (std::size_t length : {0u,13u,15u})
        assert(decode_rmi_timer_evaluation_reply(bytes,length,decoded)!=RmiCodecStatus::OK);
    assert(decode_rmi_timer_evaluation_reply(nullptr,14,decoded)!=RmiCodecStatus::OK);
    ValidatedReadValue values[5]={{Representation::UINT8,{0xA5,false},0,1,0},
        {Representation::UINT32,{0x67452301,false},1,4,0},
        {Representation::UINT32,{0xEFCDAB89,false},5,4,0},
        {Representation::UINT32,{UINT32_MAX,false},9,4,0},
        {Representation::UINT8,{0x7E,false},13,1,0}};
    assert(timer_evaluation_values_valid(values,5,bytes,14));
    assert(!timer_evaluation_values_valid(values,4,bytes,14));
    values[1].representation=Representation::INT32;
    assert(!timer_evaluation_values_valid(values,5,bytes,14));
    values[1].representation=Representation::UINT32; values[1].encoded_offset=2;
    assert(!timer_evaluation_values_valid(values,5,bytes,14));
    values[1].encoded_offset=1; values[1].encoded_length=3;
    assert(!timer_evaluation_values_valid(values,5,bytes,14));
    values[1].encoded_length=4;
    const auto selection=ReadSelection::for_timer_evaluation(target,true,false);
    TimerEvaluationPartition<1,13> bad;
    assert(!bad.validate(&target,1) && !bad.configure(&target,1));
    ReportedResultStore<0,0,0,0,0,0,1,13> bad_store;
    TimerEvaluationSample<13> bad_sample;
    assert(!bad_store.configure(&selection,1));
    assert(!bad_store.commit_timer_evaluation(target,values,5,bytes,14,1,2,3));
    assert(!bad_store.copy_timer_evaluation(target,bad_sample));
    ReportedResultStore<0,0,0,0,0,0,1,14> good;
    auto invalid=selection;invalid.target.timer_evaluation.index=0;
    assert(!good.configure(&invalid,1));
    assert(good.configure(&selection,1));
    assert(good.commit_timer_evaluation(target,values,5,bytes,14,10,20,30));
    TimerEvaluationSample<14> sample;
    assert(good.copy_timer_evaluation(target,sample) && sample.commit_id==30 && sample.raw_words[2]==UINT32_MAX);
    assert(!good.configure(&invalid,1));
    assert(!good.commit_timer_evaluation(target,values,5,bytes,13,11,21,31));
    assert(good.copy_timer_evaluation(target,sample) && sample.commit_id==30);
    ReportedResultStore<0,0,0,0,0,0,0,0> empty;
    assert(empty.configure(nullptr,0));
    TimerEvaluationSample<0> absent;
    assert(!empty.copy_timer_evaluation(target,absent));
    // A valid earlier property must not become usable when the later timer fails.
    ReadSelection pair[2]={ReadSelection::for_property({1,1,1,2},Representation::UINT8,0,true,false,RmiGetType::ACTUAL),selection};
    ReportedResultStore<1,1,0,0,0,0,1,13> atomic;
    assert(!atomic.configure(pair,2));
    const uint8_t byte=1;
    assert(!atomic.commit_property(pair[0].target.property,values[0],&byte,1,1,2,3));
    std::puts("PASS: pure timer codec/intent/domain/layout/atomicity/retry/retention guards");
}
