#include "pdo_pipeline.h"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <new>
using namespace zehnder_comfoair_q;
static unsigned allocations = 0;
void *operator new(std::size_t n) { ++allocations; if (void *p=std::malloc(n)) return p; throw std::bad_alloc(); }
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
static PdoSelection selected(uint16_t id, PdoType type, bool cache=true, bool expose=true,
                             ReceiveScope scope=ReceiveScope::WILDCARD_NODE, uint8_t node=0) {
    return {{id, type, uint8_t(pdo_type_size(type)), 3, true, false}, scope, node, cache, expose};
}
static RawStateOrigin origin(uint16_t id, uint8_t group=1, uint8_t node=1) {
    return {make_pdo_can_id(id, group, node), true, false};
}
int main() {
    PdoPipeline<0,0> empty;
    assert(empty.configure(nullptr, 0));
    const std::vector<uint8_t> one{1};
    assert(empty.receive(1, one, 0, origin(1)) == PdoReceiveResult::IGNORED_UNSELECTED);
    PdoPipeline<5,4> pipeline;
    PdoSelection entries[] = {selected(230, PdoType::UINT64), selected(210, PdoType::BOOL),
        selected(81, PdoType::UINT32, true, false, ReceiveScope::EXACT_NODE, 1),
        selected(81, PdoType::UINT32, true, true, ReceiveScope::EXACT_NODE, 2),
        selected(16, PdoType::UINT8, false, false)};
    assert(pipeline.configure(entries, 5));
    const StateIdentity wildcard{230,true,0,0};
    assert(!pipeline.get_raw_state(wildcard));
    assert(pipeline.receive(16, one, 1, origin(16)) == PdoReceiveResult::ADMITTED_NOT_CACHED);
    assert(!pipeline.get_raw_state({16,true,0,0}));
    assert(pipeline.receive(17, one, 1, origin(17)) == PdoReceiveResult::IGNORED_UNSELECTED);
    const std::vector<uint8_t> wide{1,0,0,0,0,0,0,128};
    const auto before_alloc = allocations;
    assert(pipeline.receive(230, wide, 0xfffffff0u, origin(230)) == PdoReceiveResult::STORED);
    assert(allocations == before_alloc);
    const auto sample = *pipeline.get_raw_state(wildcard);
    assert(sample.type == PdoType::UINT64 && sample.value.raw == 0x8000000000000001ULL && !sample.value.is_signed);
    assert(sample.identity.node == 1 && sample.identity.group == 1 && !sample.identity.any_node);
    assert(sample.origin.can_id == make_pdo_can_id(230,1,1) && sample.origin.extended && !sample.origin.remote_transmission_request);
    assert(sample.encoded_length == 8 && sample.encoded[0] == 1 && sample.encoded[7] == 128);
    assert(!pipeline.get_raw_state({230,false,1,0})); // actual source is not selector identity
    uint32_t age=0;
    assert(pipeline.get_age_ms(wildcard, 0x10, age) && age == 32);
    assert(pipeline.status(wildcard, 0x10, 31) == RawStateStatus::STALE);
    for (unsigned n=0; n<=9; ++n) {
        if (n==8) continue;
        assert(pipeline.receive(230, std::vector<uint8_t>(n), 20, origin(230)) == PdoReceiveResult::REJECTED_FRAME);
        assert(pipeline.get_raw_state(wildcard)->received_ms == sample.received_ms);
        assert(pipeline.get_raw_state(wildcard)->value.raw == sample.value.raw);
    }
    assert(pipeline.receive(230, wide, 20, origin(231)) == PdoReceiveResult::REJECTED_FRAME);
    auto bad_origin = origin(230); bad_origin.extended=false;
    assert(pipeline.receive(230, wide, 20, bad_origin) == PdoReceiveResult::REJECTED_FRAME);
    bad_origin = origin(230); bad_origin.remote_transmission_request=true;
    assert(pipeline.receive(230, wide, 20, bad_origin) == PdoReceiveResult::REJECTED_FRAME);
    assert(pipeline.receive(230, wide, 20, origin(230,4)) == PdoReceiveResult::REJECTED_FRAME);
    assert(pipeline.receive(230, wide, 20, origin(230,2,2)) == PdoReceiveResult::STORED);
    assert(pipeline.get_raw_state(wildcard)->identity.group == 2 && pipeline.get_raw_state(wildcard)->identity.node == 2);
    assert(pipeline.get_raw_state({230,true,0,99}) == pipeline.get_raw_state(wildcard)); // group is not key
    assert(pipeline.receive(210, {0}, 21, origin(210)) == PdoReceiveResult::STORED);
    assert(pipeline.get_raw_state({210,true,0,0})->value.raw == 0);
    assert(pipeline.receive(210, {2}, 22, origin(210)) == PdoReceiveResult::REJECTED_FRAME);
    assert(pipeline.get_raw_state({210,true,0,0})->received_ms == 21);
    const std::vector<uint8_t> duration{0xff,0xff,0xff,0xff};
    assert(pipeline.receive(81, duration, 23, origin(81,1,1)) == PdoReceiveResult::STORED);
    assert(!pipeline.get_raw_state({81,false,2,0}));
    assert(pipeline.receive(81, duration, 24, origin(81,1,2)) == PdoReceiveResult::STORED);
    assert(pipeline.get_raw_state({81,false,1,0})->received_ms == 23);
    assert(pipeline.get_raw_state({81,false,2,0})->received_ms == 24);
    assert(!pipeline.is_exposed({81,false,1,0}) && pipeline.is_exposed({81,false,2,0}));
    assert(pipeline.receive(81, duration, 25, origin(81,1,3)) == PdoReceiveResult::IGNORED_UNSELECTED);
    PdoSelection overlap[] = {selected(81,PdoType::UINT32), selected(81,PdoType::UINT32,true,true,ReceiveScope::EXACT_NODE,1)};
    assert(!pipeline.configure(overlap,2));
    assert(pipeline.get_raw_state({81,false,1,0})->received_ms == 23);
    overlap[1] = overlap[0]; assert(!pipeline.configure(overlap,2));
    auto invalid=selected(82,PdoType::UINT32); invalid.definition.registered_length=2;
    assert(!pipeline.configure(&invalid,1));
    invalid=selected(82,PdoType::UINT32); invalid.receive=static_cast<ReceiveScope>(9);
    assert(!pipeline.configure(&invalid,1));
    invalid=selected(82,PdoType::UINT32,false,true); assert(!pipeline.configure(&invalid,1));
    invalid=selected(82,PdoType::UINT32); invalid.definition.passive_receive_allowed=false;
    assert(!pipeline.configure(&invalid,1));
    invalid=selected(784,PdoType::UINT8); invalid.definition.requires_comfocool=true;
    assert(pipeline.configure(&invalid,1));
    assert(pipeline.receive(784,one,30,origin(784)) == PdoReceiveResult::REJECTED_AVAILABILITY_UNKNOWN);
    assert(!pipeline.get_raw_state({784,true,0,0}));
    assert(pipeline.configure(nullptr,0));
    assert(!pipeline.get_raw_state(wildcard));
    std::cout << "Selected numeric pipeline identity/atomicity/empty/gate/no-allocation checks PASS\n";
}
