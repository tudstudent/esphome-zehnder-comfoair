#include "pdo_decode.h"
#include "raw_state_store.h"
#include "airflow_constraints.h"
#include <cassert>
#include <iostream>
using namespace zehnder_comfoair_q;
int main() {
    RawStateStore<1> store;
    assert(store.configure({{{{230, true, 0, 0}, PdoType::UINT64}}}));
    assert(store.get_raw_state({230, true, 0, 0}) == nullptr);
    for (uint64_t literal : {uint64_t(0), uint64_t(1), (uint64_t(1)<<53)+1,
                            uint64_t(1)<<63, UINT64_MAX}) {
        std::vector<uint8_t> bytes(8);
        for (unsigned i=0; i<8; ++i) bytes[i] = uint8_t(literal >> (8*i));
        PdoValue value;
        assert(decode_pdo_value(PdoType::UINT64, bytes, value));
        assert(value.raw == literal && !value.is_signed);
        assert(store.commit({230, false, 1, 1}, PdoType::UINT64, value, bytes.data(), 8, 17,
                            {0x398041, true, false}) == RawStateCommit::STORED);
        const auto *sample = store.get_raw_state({230, true, 0, 0});
        assert(sample && sample->value.raw == literal && sample->encoded_length == 8);
        for (unsigned i=0; i<8; ++i) assert(sample->encoded[i] == bytes[i]);
    }
    PdoValue unchanged{123, true};
    for (unsigned size=0; size<=9; ++size) {
        if (size == 8) continue;
        assert(!decode_pdo_value(PdoType::UINT64, std::vector<uint8_t>(size), unchanged));
        assert(unchanged.raw == 123 && unchanged.is_signed);
    }
    assert(airflow_constraints_to_string(UINT64_MAX).find("0xffffffffffffffff") == 0);
    assert(pdo_type_size(PdoType::UINT64) == 8);
    std::cout << "UINT64 exact codec/store/format checks PASS\n";
}
