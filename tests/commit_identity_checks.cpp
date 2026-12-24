#include "pdo_pipeline.h"
#include <cassert>
#include <iostream>
using namespace zehnder_comfoair_q;
int main() {
    PdoPipeline<2,2> pipeline;
    const PdoSelection selected[] = {
        {{230,Representation::UINT64,8,true,false},ReceiveScope::WILDCARD_NODE,0,true,true},
        {{81,Representation::UINT32,4,true,false},ReceiveScope::EXACT_NODE,1,true,true},
    };
    assert(pipeline.configure(selected,2));
    const StateIdentity key{230,true,0,0};
    const auto receive = [&](uint64_t value,uint32_t time,uint8_t node,uint8_t group) {
        std::vector<uint8_t> bytes(8);
        for (unsigned i=0;i<8;++i) bytes[i]=uint8_t(value>>(i*8));
        return pipeline.receive(230,bytes,time,{make_pdo_can_id(230,group,node),true,false});
    };
    assert(receive(1,17,1,1)==PdoReceiveResult::STORED);
    const auto first=*pipeline.get_raw_state(key);
    assert(first.commit_id!=0 && first.received_ms==17);
    assert(receive(2,17,1,1)==PdoReceiveResult::STORED);
    const auto second=*pipeline.get_raw_state(key);
    assert(second.commit_id>first.commit_id && second.received_ms==first.received_ms);
    assert(second.identity.node==first.identity.node && second.value.raw==2);
    assert(receive(2,17,1,1)==PdoReceiveResult::STORED);
    const auto repeated=*pipeline.get_raw_state(key);
    assert(repeated.commit_id>second.commit_id); // Equal value/time/source still a new commit.
    assert(pipeline.receive(230,{1},18,{make_pdo_can_id(230,1,1),true,false})==PdoReceiveResult::REJECTED_FRAME);
    assert(pipeline.get_raw_state(key)->commit_id==repeated.commit_id);
    assert(receive(3,0xfffffff0,2,2)==PdoReceiveResult::STORED);
    const auto cross=*pipeline.get_raw_state(key);
    assert(cross.commit_id==repeated.commit_id+1 && cross.identity.node==2 && cross.identity.group==2);
    assert(pipeline.status(key,0x10,31)==RawStateStatus::STALE);
    assert(receive(4,0x10,2,2)==PdoReceiveResult::STORED);
    const uint64_t wrapped=pipeline.get_raw_state(key)->commit_id;
    assert(wrapped>cross.commit_id);
    assert(pipeline.receive(81,{0,0,0,0},0x10,{make_pdo_can_id(81,1,1),true,false})==PdoReceiveResult::STORED);
    assert(pipeline.get_raw_state({81,false,1,0})->commit_id>wrapped);
    const uint64_t last=pipeline.get_raw_state({81,false,1,0})->commit_id;
    assert(pipeline.configure(nullptr,0));
    assert(pipeline.configure(selected,2));
    assert(!pipeline.get_raw_state(key));
    assert(receive(5,17,1,1)==PdoReceiveResult::STORED);
    assert(pipeline.get_raw_state(key)->commit_id>last); // No token reuse on reset/configure.
    uint64_t exhausted=UINT64_MAX-1,next=0;
    assert(advance_commit_identity(exhausted,next) && next==UINT64_MAX && exhausted==UINT64_MAX);
    next=123;
    assert(!advance_commit_identity(exhausted,next) && next==123 && exhausted==UINT64_MAX);
    assert(!advance_commit_identity(exhausted,next));
    std::cout << "PASS: exact commit identity same-ms/source/value, cross-source, reset, wrap and allocator exhaustion\n";
}
