// Separate opted-in translation unit for P5 bridge multi-TU guard consistency.
#include "reported_store.h"
#include "read_privileged_test_fixture.h"

#include <cstdint>

bool read_bridge_peer_seed(zehnder_comfoair_q::ReportedStore<2, 2> &store, uint64_t high_water,
                           uint64_t &observed) {
    using zehnder_comfoair_q::ReadPrivilegedTestFixture;
    const bool seeded = ReadPrivilegedTestFixture::seed_reported_store(store, high_water);
    observed = ReadPrivilegedTestFixture::reported_store_high_water(store);
    return seeded;
}

uint64_t read_bridge_peer_high_water(const zehnder_comfoair_q::ReportedStore<2, 2> &store) {
    return zehnder_comfoair_q::ReadPrivilegedTestFixture::reported_store_high_water(store);
}
