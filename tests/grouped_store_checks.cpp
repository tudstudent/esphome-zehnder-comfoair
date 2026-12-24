#include "components/zehnder_comfoair_read/reported_store.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

using namespace zehnder_comfoair_q;

int main() {
    ReportedStore<2, 32> store;
    const ReadSelection selections[2] = {
        ReadSelection::for_property({1, 1, 1, 20}, Representation::TEXT, 32, true, false,
                                    RmiGetType::ACTUAL),
        ReadSelection::for_property({1, 26, 1, 4}, Representation::TEXT, 32, true, false,
                                    RmiGetType::ACTUAL),
    };
    assert(store.configure(selections, 2));

    const uint8_t alpha[] = {'A', 0};
    const ValidatedReadValue alpha_value{Representation::TEXT, {}, 0, 2, 1};
    assert(store.commit({1, 1, 1, 20}, alpha_value, alpha, 2, 1, 0x1F000001, 1));
    ReportedSample<32> sample;
    assert(store.copy({1, 1, 1, 20}, sample));
    assert((sample.source == ReadSource{1, 1, 1, 20}));
    assert(sample.representation == Representation::TEXT);
    assert(sample.text_length == 1 && sample.length == 2);
    assert(sample.encoded[0] == 'A' && sample.encoded[1] == 0);
    assert(sample.commit_id == 1);

    const uint8_t beta[] = {'B', 0};
    const ValidatedReadValue beta_value{Representation::TEXT, {}, 0, 2, 1};
    assert(store.commit({1, 26, 1, 4}, beta_value, beta, 2, 2, 0x1F000002, 2));
    ReportedSample<32> second;
    assert(store.copy({1, 26, 1, 4}, second));
    assert((second.source == ReadSource{1, 26, 1, 4}));
    assert(second.encoded[0] == 'B' && second.commit_id == 2);

    const ValidatedReadValue wrong_type{Representation::UINT16, {}, 0, 2, 0};
    assert(!store.commit({1, 1, 1, 20}, wrong_type, alpha, 2, 3, 0x1F000003, 3));
    assert(store.copy({1, 1, 1, 20}, sample) && sample.commit_id == 1 &&
           sample.encoded[0] == 'A');

    uint8_t over_budget[33] = {};
    over_budget[32] = 0;
    const ValidatedReadValue over_value{Representation::TEXT, {}, 0, 33, 32};
    assert(!store.commit({1, 1, 1, 20}, over_value, over_budget, 33, 4,
                         0x1F000004, 4));
    assert(store.copy({1, 1, 1, 20}, sample) && sample.commit_id == 1 &&
           sample.text_length == 1 && sample.encoded[0] == 'A');

    const uint8_t unterminated[] = {'X', 'Y'};
    const ValidatedReadValue unterminated_value{Representation::TEXT, {}, 0, 2, 1};
    assert(!store.commit({1, 1, 1, 20}, unterminated_value, unterminated, 2, 5,
                         0x1F000005, 5));
    assert(store.copy({1, 1, 1, 20}, sample) && sample.commit_id == 1 &&
           sample.encoded[0] == 'A');

    assert(!store.configure(selections, 2));
    std::puts("PASS: grouped TEXT ReportedStore typed boundaries (assertions not counted)");
    return 0;
}
