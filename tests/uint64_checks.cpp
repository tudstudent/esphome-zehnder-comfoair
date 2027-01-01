#include "representation.h"
#include "pdo_pipeline.h"
#include "raw_state_store.h"
#include "airflow_constraints.h"
#include <cassert>
#include <iostream>
using namespace zehnder_comfoair_q;
int main() {
    using Store = RawStateStore<StateIdentity, 1, 8, PdoStatePolicy>;
    Store store;
    const std::array<Store::Selection, 1> selections{{
        {StateIdentity{230, true, 0, 0}, Representation::UINT64, 0},
    }};
    assert(store.configure(selections));
    assert(store.get_raw_state({230, true, 0, 0}) == nullptr);
    for (uint64_t literal : {uint64_t(0), uint64_t(1), (uint64_t(1)<<53)+1,
                            uint64_t(1)<<63, UINT64_MAX}) {
        std::vector<uint8_t> bytes(8);
        for (unsigned i=0; i<8; ++i) bytes[i] = uint8_t(literal >> (8*i));
        RepresentationValue value;
        assert(decode_representation(Representation::UINT64, bytes.data(), bytes.size(), 0, value) ==
               DecodeStatus::OK);
        assert(value.numeric.raw == literal && !value.numeric.is_signed);
        assert(value.representation == Representation::UINT64 && value.encoded_length == 8);
        assert(store.commit({230, false, 1, 1}, value, 17, {0x398041, true, false}) ==
               RawStateCommit::STORED);
        const auto *sample = store.get_raw_state({230, true, 0, 0});
        assert(sample && sample->representation == Representation::UINT64 &&
               sample->value.raw == literal && sample->encoded_length == 8);
        for (unsigned i=0; i<8; ++i) assert(sample->encoded[i] == bytes[i]);
    }
    RepresentationValue unchanged;
    unchanged.representation = Representation::UINT64;
    unchanged.numeric.raw = 123;
    unchanged.numeric.is_signed = true;
    const uint8_t sentinel[1] = {0x7b};
    unchanged.encoded = sentinel;
    unchanged.encoded_length = 1;
    unchanged.text_length = 0;
    for (unsigned size=0; size<=9; ++size) {
        if (size == 8) continue;
        std::vector<uint8_t> bytes(size, 0x7b);
        assert(decode_representation(Representation::UINT64, bytes.data(), bytes.size(), 0, unchanged) ==
               DecodeStatus::WIDTH_MISMATCH);
        assert(unchanged.representation == Representation::UINT64 && unchanged.numeric.raw == 123 &&
               unchanged.numeric.is_signed && unchanged.encoded == sentinel &&
               unchanged.encoded_length == 1 && unchanged.text_length == 0);
    }
    assert(airflow_constraints_to_string(UINT64_MAX).find("0xffffffffffffffff") == 0);
    assert(representation_width(Representation::UINT64) == 8);
    std::cout << "UINT64 exact codec/store/format checks PASS\n";
}
