#include "raw_state_store.h"
#include <cassert>
#include <iostream>
using namespace zehnder_comfoair_q;
int main() {
    RawStateStore<3> store;
    using Selection = RawStateStore<3>::Selection;
    const std::array<Selection,3> selections{{{{1,true,0,0},PdoType::INT64},
        {{2,false,1,0},PdoType::UINT16}, {{2,false,2,0},PdoType::UINT16}}};
    assert(store.configure(selections));
    assert(!store.get_raw_state({1,true,0,0}));
    const uint8_t bytes[]={0,0,0,0,0,0,0,128};
    assert(store.commit({1,false,3,1},PdoType::INT64,{0x8000000000000000ULL,true},bytes,8,7,{1,true,false}) == RawStateCommit::STORED);
    const auto previous=*store.get_raw_state({1,true,0,0});
    assert(previous.value.signed_value() == INT64_MIN && previous.received_ms == 7);
    assert(store.commit({1,false,3,1},PdoType::UINT64,{1,false},bytes,8,8,{}) == RawStateCommit::TYPE_MISMATCH);
    assert(store.commit({1,false,3,1},PdoType::INT64,{1,true},nullptr,8,8,{}) == RawStateCommit::INVALID_INPUT);
    assert(store.commit({1,false,3,1},PdoType::INT64,{1,true},bytes,7,8,{}) == RawStateCommit::WIDTH_MISMATCH);
    assert(store.commit({1,false,3,1},PdoType::INT64,{1,false},bytes,8,8,{}) == RawStateCommit::INVALID_VALUE);
    assert(store.get_raw_state({1,true,0,0})->value.raw == previous.value.raw && store.get_raw_state({1,true,0,0})->received_ms == 7);
    auto duplicate=selections; duplicate[2]=duplicate[1];
    assert(!store.configure(duplicate));
    assert(store.get_raw_state({1,true,0,0})->value.raw == previous.value.raw);
    const uint8_t value[]={0x34,0x12};
    assert(store.commit({2,false,1,3},PdoType::UINT16,{0x1234,false},value,2,9,{}) == RawStateCommit::STORED);
    assert(!store.get_raw_state({2,false,2,0}));
    assert(store.get_raw_state({2,false,1,7})->value.raw == 0x1234);
    RawStateStore<0> empty;
    assert(empty.configure({}) && !empty.get_raw_state({1,true,0,0}));
    std::cout << "Numeric store exact signed/identity/atomic rejection checks PASS\n";
}
