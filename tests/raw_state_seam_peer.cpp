// Second translation unit for the opted-in raw-state fixture checks.
//
// Compiled by tests/test_raw_state_seam.py with the same whole-target guard
// (-DZEHNDER_RAW_STATE_TEST_ACCESS=1) as tests/raw_state_seam_checks.cpp and
// linked into one test executable. This proves that separate translation units
// sharing the same RawStateStore instantiation see one consistent opted-in
// class definition and fixture declaration. Never link this file into a default
// or production build.

#include <cstdint>

#include "raw_state_store.h"
#include "raw_state_test_fixture.h"

using SeamPeerStore = zehnder_comfoair_q::RawStateStore<uint16_t, 2, 8>;

bool raw_state_seam_peer_seed(SeamPeerStore &store, uint64_t high_water, uint64_t &observed) {
    using zehnder_comfoair_q::RawStateStorePrivilegedTestFixture;
    if (!RawStateStorePrivilegedTestFixture::seed_high_water(store, high_water))
        return false;
    observed = RawStateStorePrivilegedTestFixture::high_water(store);
    return true;
}

uint64_t raw_state_seam_peer_high_water(const SeamPeerStore &store) {
    return zehnder_comfoair_q::RawStateStorePrivilegedTestFixture::high_water(store);
}
